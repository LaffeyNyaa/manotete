#ifndef MANOTETE_GAME_RECORDING_CAPTURE_JOURNAL_H
#define MANOTETE_GAME_RECORDING_CAPTURE_JOURNAL_H

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>

#include "manotete/game/recording/definition.h"
#include "manotete/game/recording/event.h"
#include "manotete/game/recording/manifest.h"

namespace manotete::game::recording::recorder_detail {
struct encoded_voice {
    /// Completion time that keeps the journal monotonic; the clip keeps its own
    /// first-chunk time in the event.
    std::uint64_t time_ms = 0;

    voice_event voice;
};

/// Everything the journal needs from the recorder that owns it.
struct journal_setup {
    std::string directory;
    std::string events_path;
    manifest meta;
    std::uint64_t start_ticks = 0;
    int worker_count = 2;

    /// Called from worker threads for every write failure.
    std::function<void(std::string)> report_failure;

    /// True once any failure of the recording was reported.
    std::function<bool()> failed;
};

/// Buffers captured events, flushes them from workers, and writes the journal
/// tail, the final manifest and the done marker. All file I/O happens on the
/// workers; the recorder only feeds it.
class capture_journal {
  public:
    explicit capture_journal(journal_setup setup);

    ~capture_journal();

    capture_journal(const capture_journal &) = delete;
    capture_journal &operator=(const capture_journal &) = delete;
    capture_journal(capture_journal &&) = delete;
    capture_journal &operator=(capture_journal &&) = delete;

    /// Queues background work; false when the pool cannot queue it.
    /// @throws std::bad_alloc when queueing the job allocates.
    bool submit(std::function<void()> work);

    /// Queues one character definition; the lines keep capture order.
    /// @throws std::bad_alloc when queueing the definition allocates.
    void append_character(character_definition value);

    /// Buffers a captured event, timestamped monotonically by the journal.
    void push(event value);

    /// Buffers an event from before capture began: it keeps time zero and does
    /// not start the playable duration of an otherwise silent session.
    void push_seed(event value);

    /// @throws std::bad_alloc or std::runtime_error on allocation or I/O.
    void push_voice(encoded_voice value);

    /// @throws std::bad_alloc or std::runtime_error on allocation or I/O.

    /// Collects worker results and flushes buffered events when due.
    void update(std::uint64_t now_ticks);

    /// Saves the journal tail, the final manifest and the done marker once
    /// every queued job finished. The fallback duration is what the manifest
    /// carries when the journal recorded nothing to measure against.
    void finish(std::int64_t end_ms,
                std::chrono::milliseconds fallback_duration);

    [[nodiscard]] bool finished() const;

    /// Waits up to `timeout` for the save; false when it is still running.
    /// @throws std::system_error when waiting on the journal mutex fails.
    [[nodiscard]] bool wait_finished(std::chrono::milliseconds timeout) const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::recording::recorder_detail

#endif // MANOTETE_GAME_RECORDING_CAPTURE_JOURNAL_H
