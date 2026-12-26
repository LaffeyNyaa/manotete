#include "manotete/game/recording/capture_journal.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <exception>
#include <functional>
#include <iterator>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <scope_guard.hpp>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/task_pool.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/recording/definition.h"
#include "manotete/game/recording/event.h"
#include "manotete/game/recording/journal.h"
#include "manotete/game/recording/manifest.h"
#include "manotete/game/recording/paths.h"
#include "manotete/game/recording/recording_io.h"

namespace manotete::game::recording::recorder_detail {
namespace {
namespace file = engine::platform::file;
namespace keys = engine::i18n::key;

constexpr std::size_t max_pending_events = 256;
constexpr std::size_t max_pending_bytes = std::size_t{64} * 1024U;

/// How often one character batch is rewritten before the recording gives up on
/// it, so a permanently failing disk cannot keep the worker retrying forever.
constexpr std::size_t max_character_write_attempts = 3;
} // namespace

struct capture_journal::impl {
    /// One encoded event line waiting for the next flush.
    struct journal_line {
        std::uint64_t time_ms = 0;
        std::string line;
    };

    /// Remembers that one queued job settled, so a job the pool drops at
    /// shutdown is neither counted twice nor reported after it already ran.
    struct job_ticket {
        std::atomic<bool> settled{false};
    };

    /// One finished worker job the journal still has to collect.
    struct worker_result {
        enum class kind : std::uint8_t { Flush, Voice };

        kind type = kind::Flush;
        bool ok = false;
        std::uint64_t time_ms = 0;
        voice_event voice;
    };

    explicit impl(journal_setup setup)
        : directory(std::move(setup.directory)),
          events_path(std::move(setup.events_path)),
          meta(std::move(setup.meta)),
          report_failure(std::move(setup.report_failure)),
          any_failure(std::move(setup.failed)),
          last_flush_ticks(setup.start_ticks),
          workers(
              std::make_unique<engine::core::task_pool>(setup.worker_count)) {}

    bool submit(std::function<void()> work) {
        auto ticket = std::make_shared<job_ticket>();

        outstanding.fetch_add(1, std::memory_order_relaxed);

        bool queued = false;

        try {
            queued = workers->submit({
                .work =
                    [this, ticket, work = std::move(work)]() mutable {
                        // Settling may write the journal tail and the manifest
                        // on a pool thread whose unwind has nothing to
                        // propagate into; record a failure for the main thread.
                        const auto guard = sg::make_scope_guard([this, ticket] {
                            try {
                                settle(ticket);
                            } catch (...) {
                                settle_failed.store(true,
                                                    std::memory_order_release);
                            }
                        });

                        work();
                    },
                .discard =
                    [this, ticket] {
                        if (!ticket->settled.load(std::memory_order_acquire)) {
                            report_failure(localized(keys::errSaveFailed));
                        }

                        settle(ticket);
                    },
            });
        } catch (const std::exception &) {
            queued = false;
        }

        if (!queued) {
            outstanding.fetch_sub(1, std::memory_order_acq_rel);
            return false;
        }

        return true;
    }

    void append_character(character_definition value) {
        {
            const std::scoped_lock lock(characters_mutex);
            pending_characters.push_back(std::move(value));

            if (characters_in_flight) {
                return;
            }

            characters_in_flight = true;
        }

        if (submit([this] { write_characters(); })) {
            return;
        }

        {
            const std::scoped_lock lock(characters_mutex);
            pending_characters.clear();
            characters_in_flight = false;
        }

        report_failure(localized(keys::packageErrorSave));
    }

    /// Writes the batch until one definition fails, returning the count that
    /// landed and setting the error text to report.
    /// @param batch Read-only std::vector<character_definition> borrowed for
    /// the call.
    /// @param failure Borrowed std::string supplied by the caller.
    /// @return Computed count or index.
    /// @throws std::bad_alloc when allocating state or buffers.
    std::size_t write_batch(const std::vector<character_definition> &batch,
                            std::string &failure) const {
        std::size_t written = 0;

        for (; written < batch.size(); ++written) {
            std::string error;

            if (definition::append_character_definition(
                    directory, batch.at(written), error)) {
                continue;
            }

            failure = error.empty() ? localized(keys::packageErrorSave)
                                    : std::move(error);

            break;
        }

        return written;
    }

    /// Re-queues the unwritten batch tail ahead of anything appended while it
    /// was in flight; an exhausted run drops the queue instead.
    /// @param batch Read-only std::vector<character_definition> borrowed for
    /// the call.
    /// @param written Count or index used by written.
    /// @param exhausted True to enable exhausted; false to leave it off.
    /// @throws std::bad_alloc when allocating state or buffers.
    void requeue_characters(const std::vector<character_definition> &batch,
                            std::size_t written, bool exhausted) {
        const std::scoped_lock lock(characters_mutex);

        if (exhausted) {
            pending_characters.clear();
        } else {
            std::vector<character_definition> remainder;

            remainder.reserve(batch.size() - written +
                              pending_characters.size());

            remainder.insert(
                remainder.end(),
                std::make_move_iterator(batch.begin() +
                                        static_cast<std::ptrdiff_t>(written)),
                std::make_move_iterator(batch.end()));

            remainder.insert(
                remainder.end(),
                std::make_move_iterator(pending_characters.begin()),
                std::make_move_iterator(pending_characters.end()));

            pending_characters = std::move(remainder);
        }

        characters_in_flight = false;
    }

    /// Writes queued definitions in capture order. An unwritten batch stays
    /// queued, so the next append retries the failed definition and everything
    /// behind it; only a bounded run of failures gives up and reports, instead
    /// of dropping the rest silently or retrying without end.
    /// @throws std::bad_alloc when allocating state or buffers.
    void write_characters() {
        for (;;) {
            std::vector<character_definition> batch;

            {
                const std::scoped_lock lock(characters_mutex);
                batch = std::move(pending_characters);
                pending_characters.clear();

                if (batch.empty()) {
                    characters_in_flight = false;
                    character_attempts = 0;
                    return;
                }
            }

            std::string failure;
            const std::size_t written = write_batch(batch, failure);

            if (written == batch.size()) {
                character_attempts = 0;
                continue;
            }

            const bool exhausted =
                ++character_attempts >= max_character_write_attempts;

            requeue_characters(batch, written, exhausted);

            if (exhausted) {
                character_attempts = 0;
            }

            report_failure(failure);
            return;
        }
    }

    void push(event value) {
        value.time_ms = next_time(value.time_ms);
        pending_bytes += push_line(pending, value);

        if (!flush_in_flight && (pending.size() >= max_pending_events ||
                                 pending_bytes >= max_pending_bytes)) {
            request_flush();
        }
    }

    void push_seed(event value) {
        value.time_ms = 0;
        pending_bytes += push_line(pending, value);
    }

    void push_voice(encoded_voice value) {
        worker_result result;
        result.type = worker_result::kind::Voice;
        result.time_ms = value.time_ms;
        result.voice = std::move(value.voice);

        const std::scoped_lock lock(results_mutex);
        results.push_back(std::move(result));
    }

    void update(std::uint64_t now_ticks) {
        flush_settle_warning();

        while (workers->poll()) {
        }

        collect(pending, now_ticks);

        if (flush_in_flight || pending.empty()) {
            return;
        }

        const bool due = now_ticks - last_flush_ticks >= flush_interval_ms;

        const bool full = pending.size() >= max_pending_events ||
                          pending_bytes >= max_pending_bytes;

        if (due || full) {
            request_flush();
        }
    }

    void finish(std::int64_t end_ms,
                std::chrono::milliseconds fallback_duration) {
        if (finish_started.exchange(true, std::memory_order_acq_rel)) {
            return;
        }

        final_end_ms = end_ms;

        final_fallback_duration =
            static_cast<std::uint64_t>(fallback_duration.count());

        final_lines = std::move(pending);
        pending.clear();
        pending_bytes = 0;

        finish_requested.store(true, std::memory_order_release);

        if (!submit([] {})) {
            maybe_finalize();
        }
    }

    bool finished() const {
        return finished_flag.load(std::memory_order_acquire);
    }

    bool wait_finished(std::chrono::milliseconds timeout) const {
        std::unique_lock<std::mutex> lock(wait_mutex);

        return wait_condition.wait_for(lock, timeout, [this] {
            return finished_flag.load(std::memory_order_acquire);
        });
    }

    std::uint64_t next_time(std::uint64_t time) {
        if (has_events && time < last_event_time) {
            time = last_event_time;
        }

        has_events = true;
        last_event_time = time;
        return time;
    }

    /// Encodes one event line and appends it, returning its byte size.
    /// @param out Caller-owned result filled on success.
    /// @param value Value read from the parsed structure without taking
    /// ownership.
    /// @return Computed count or index.
    /// @throws std::bad_alloc when allocating state or buffers.
    static std::size_t push_line(std::vector<journal_line> &out,
                                 const event &value) {
        const std::uint64_t time_ms = value.time_ms;
        std::string line = encode_event(value);
        const std::size_t size = line.size();

        out.push_back({.time_ms = time_ms, .line = std::move(line)});
        return size;
    }

    /// Moves every finished worker result into `out`, keeping the journal
    /// sorted; a flush result closes the flush window.
    /// @param out Caller-owned result filled on success.
    /// @param now_ticks Monotonic tick count used to stamp new lines.
    /// @throws std::bad_alloc when allocating state or buffers.
    void collect(std::vector<journal_line> &out, std::uint64_t now_ticks) {
        std::deque<worker_result> batch;

        {
            const std::scoped_lock lock(results_mutex);
            batch.swap(results);
        }

        for (worker_result &result : batch) {
            if (result.type == worker_result::kind::Flush) {
                flush_in_flight = false;
                last_flush_ticks = now_ticks;

                if (!result.ok) {
                    report_failure(localized(keys::errSaveFailed));
                }

                continue;
            }

            event value;
            value.time_ms = next_time(result.time_ms);
            value.kind = event_kind::Voice;
            value.voice = std::move(result.voice);
            pending_bytes += push_line(out, value);
        }
    }

    void request_flush() {
        if (flush_in_flight || pending.empty()) {
            return;
        }

        flush_in_flight = true;

        auto snapshot =
            std::make_shared<std::vector<journal_line>>(std::move(pending));

        pending.clear();
        pending_bytes = 0;

        if (submit([this, snapshot] {
                std::vector<std::string> lines;
                lines.reserve(snapshot->size());

                for (journal_line &line : *snapshot) {
                    lines.push_back(std::move(line.line));
                }

                worker_result result;

                result.type = worker_result::kind::Flush;
                result.ok = journal_io::append_events(events_path, lines);
                push_result(std::move(result));
            })) {
            return;
        }

        pending = std::move(*snapshot);
        pending_bytes = 0;

        for (const journal_line &line : pending) {
            pending_bytes += line.line.size();
        }

        flush_in_flight = false;
    }

    void push_result(worker_result result) {
        const std::scoped_lock lock(results_mutex);
        results.push_back(std::move(result));
    }

    void settle(const std::shared_ptr<job_ticket> &ticket) {
        if (ticket->settled.exchange(true, std::memory_order_acq_rel)) {
            return;
        }

        if (outstanding.fetch_sub(1, std::memory_order_acq_rel) != 1) {
            return;
        }

        maybe_finalize();
    }

    void maybe_finalize() {
        if (!finish_requested.load(std::memory_order_acquire)) {
            return;
        }

        if (outstanding.load(std::memory_order_acquire) != 0) {
            return;
        }

        finalize();
    }

    /// Writes the journal tail, the final manifest and the done marker; runs
    /// once, on the thread that settled the last queued job.
    /// @throws std::bad_alloc or std::exception when allocating or when file,
    /// JSON or engine
    ///         operations fail.
    void finalize() {
        if (finalize_started.exchange(true, std::memory_order_acq_rel)) {
            return;
        }

        try {
            collect(final_lines, last_flush_ticks);

            if (!final_lines.empty()) {
                std::vector<std::string> lines;
                lines.reserve(final_lines.size());

                for (journal_line &line : final_lines) {
                    lines.push_back(std::move(line.line));
                }

                if (!journal_io::append_events(events_path, lines)) {
                    report_failure(localized(keys::errSaveFailed));
                }
            }

            manifest saved = meta;
            saved.end_ms = final_end_ms;

            saved.duration_ms =
                has_events ? last_event_time : final_fallback_duration;

            std::string error;

            if (!manifest_io::write_manifest(directory, saved, error)) {
                report_failure(error.empty() ? localized(keys::packageErrorSave)
                                             : std::move(error));
            }

            if (!file::file_io::write_text(
                    file::join({.directory = directory, .name = done_name}),
                    "")) {
                report_failure(localized(keys::errSaveFailed));
            }

            if (!any_failure()) {
                engine::core::log_info(keys::logRecordingSaved,
                                       directory.c_str());
            }
        } catch (const std::exception &error) {
            report_failure(error.what());
        } catch (...) {
            report_failure(localized(keys::logUnexpectedErrorUnknown));
        }

        finished_flag.store(true, std::memory_order_release);
        wait_condition.notify_all();
    }

    std::string directory;
    std::string events_path;
    manifest meta;
    std::function<void(std::string)> report_failure;
    std::function<bool()> any_failure;
    std::uint64_t last_event_time = 0;
    std::uint64_t last_flush_ticks = 0;
    bool has_events = false;
    bool flush_in_flight = false;
    std::size_t pending_bytes = 0;
    std::vector<journal_line> pending;
    std::vector<journal_line> final_lines;
    std::int64_t final_end_ms = 0;
    std::uint64_t final_fallback_duration = 0;
    std::deque<worker_result> results;
    std::mutex results_mutex;
    std::vector<character_definition> pending_characters;
    std::mutex characters_mutex;
    bool characters_in_flight = false;
    std::size_t character_attempts = 0;
    std::atomic<std::size_t> outstanding{0};
    std::atomic<bool> finish_started{false};
    std::atomic<bool> finish_requested{false};
    std::atomic<bool> finalize_started{false};
    std::atomic<bool> finished_flag{false};

    /// Set by a settling worker whose own failure report could not be made;
    /// mutable because the main thread clears it while the journal is observed
    /// through a const wait.
    mutable std::atomic<bool> settle_failed{false};

    void flush_settle_warning() const {
        if (settle_failed.exchange(false, std::memory_order_acq_rel)) {
            engine::core::log_message(engine::core::log_level::Warning,
                                      keys::logUnexpectedErrorUnknown);
        }
    }

    mutable std::mutex wait_mutex;
    mutable std::condition_variable wait_condition;

    /// Declared last so it is destroyed first: its pool joins the workers while
    /// every member they reach is still alive.
    std::unique_ptr<engine::core::task_pool> workers;
};

capture_journal::capture_journal(journal_setup setup)
    : impl_(std::make_unique<impl>(std::move(setup))) {}

capture_journal::~capture_journal() = default;

bool capture_journal::submit(std::function<void()> work) {
    return impl_->submit(std::move(work));
}

void capture_journal::append_character(character_definition value) {
    impl_->append_character(std::move(value));
}

void capture_journal::push(event value) { impl_->push(std::move(value)); }

void capture_journal::push_seed(event value) {
    impl_->push_seed(std::move(value));
}

void capture_journal::push_voice(encoded_voice value) {
    impl_->push_voice(std::move(value));
}

void capture_journal::update(std::uint64_t now_ticks) {
    impl_->update(now_ticks);
}

void capture_journal::finish(std::int64_t end_ms,
                             std::chrono::milliseconds fallback_duration) {
    impl_->finish(end_ms, fallback_duration);
}

bool capture_journal::finished() const { return impl_->finished(); }

bool capture_journal::wait_finished(std::chrono::milliseconds timeout) const {
    const bool waited = impl_->wait_finished(timeout);
    // The failing settle ran on a worker that could not allocate its log line,
    // so this last main-thread pass writes it before the recorder drops the
    // journal.
    impl_->flush_settle_warning();
    return waited;
}
} // namespace manotete::game::recording::recorder_detail
