#include "mano/game/recording/library.h"

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <exception>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>
#include <nlohmann/json.hpp>

#include "mano/engine/core/log.h"
#include "mano/engine/core/task.h"
#include "mano/engine/i18n/locale.h"
#include "mano/engine/platform/file.h"

#include "mano/game/net/protocol.h"
#include "mano/game/recording/event.h"
#include "mano/game/recording/journal.h"
#include "mano/game/recording/manifest.h"
#include "mano/game/recording/package.h"
#include "mano/game/recording/paths.h"
#include "mano/game/recording/recorder.h"

namespace mano::game::recording {

namespace {

namespace file = engine::platform::file;
namespace fs = std::filesystem;
namespace keys = engine::i18n::key;

constexpr std::uint64_t short_recording_ms = 180000;

using file::native_path;
using json = nlohmann::ordered_json;

bool is_space(char value) {
    return value == ' ' || value == '\t' || value == '\n' || value == '\r';
}

std::string trim(std::string_view value) {
    std::size_t begin = 0;
    std::size_t end = value.size();

    while (begin < end && is_space(value[begin])) {
        ++begin;
    }

    while (end > begin && is_space(value[end - 1])) {
        --end;
    }

    return std::string(value.substr(begin, end - begin));
}

std::string localized(std::string_view text_key) {
    return std::string(engine::i18n::tr(text_key));
}

bool valid_directory_name(const std::string &name) {
    if (name.empty() || name == "." || name == "..") {
        return false;
    }

    return name.find('/') == std::string::npos &&
           name.find('\\') == std::string::npos;
}

bool is_directory(const std::string &path) {
    SDL_PathInfo info;

    return SDL_GetPathInfo(path.c_str(), &info) &&
           info.type == SDL_PATHTYPE_DIRECTORY;
}

std::vector<std::string> subdirectory_names(const std::string &root) {
    std::vector<std::string> names;
    int count = 0;
    char **entries = SDL_GlobDirectory(root.c_str(), "*", 0, &count);

    for (int index = 0; entries != nullptr && index < count; ++index) {
        names.emplace_back(entries[index]);
    }

    SDL_free(entries);
    return names;
}

std::uint64_t directory_size(const std::string &directory) {
    std::uint64_t total = 0;
    std::error_code error;

    fs::recursive_directory_iterator iterator(
        native_path(directory), fs::directory_options::skip_permission_denied,
        error);

    const fs::recursive_directory_iterator finish;

    while (!error && iterator != finish) {
        std::error_code entry_error;

        if (iterator->is_regular_file(entry_error)) {
            const auto size = iterator->file_size(entry_error);

            if (!entry_error) {
                total += static_cast<std::uint64_t>(size);
            }
        }

        iterator.increment(error);
    }

    return total;
}

/** read_manifest reports a manifest of another format version as unreadable,
    but such a recording must not be repaired as if it were interrupted. */
bool manifest_has_incompatible_version(const std::string &directory) {
    try {
        const json root =
            json::parse(file::read_text(file::join(directory, manifest_name)),
                        nullptr, false);

        if (!root.is_object()) {
            return false;
        }

        const auto version = root.find("format_version");

        return version != root.end() && version->is_number_integer() &&
               !format_version_supported(
                   static_cast<int>(version->get<std::int64_t>()));
    } catch (const std::exception &) {
        return false;
    }
}

bool fail_text(std::string &error, const std::string &detail,
               std::string_view fallback_key) {
    error = detail.empty() ? localized(fallback_key) : detail;
    return false;
}

/** Turns an interrupted recording directory into a finalized one: the journal
    still holds every event, so it becomes the source of the duration and the
    partial manifest keeps whatever the crashed session already wrote. */
bool finalize_recording(const std::string &directory, const std::string &name,
                        const manifest *partial, manifest &out,
                        std::string &error) {
    std::vector<event> events;
    std::string journal_error;

    if (!read_events(file::join(directory, events_name), events,
                     journal_error)) {
        return fail_text(error, journal_error, keys::recordingErrorCorrupt);
    }

    manifest repaired = partial != nullptr ? *partial : manifest{};
    repaired.format_version = format_version;
    repaired.protocol_version = static_cast<int>(net::protocol_version);
    repaired.name = name;
    repaired.recovered = true;

    const std::uint64_t duration = events.empty() ? 0 : events.back().time_ms;

    repaired.duration_ms = duration;
    repaired.end_ms = repaired.start_ms + static_cast<std::int64_t>(duration);

    std::string write_error;

    if (!write_manifest(directory, repaired, write_error)) {
        return fail_text(error, write_error, keys::packageErrorSave);
    }

    file::write_text(file::join(directory, done_name), "");

    out = std::move(repaired);
    return true;
}

std::vector<recording_info> scan_root(const std::string &root) {
    std::vector<recording_info> entries;

    for (const std::string &name : subdirectory_names(root)) {
        const std::string directory = file::join(root, name);

        if (!is_directory(directory)) {
            continue;
        }

        manifest meta;
        std::string error;

        const bool manifest_ok = read_manifest(directory, meta, error);

        const bool has_events =
            file::exists(file::join(directory, events_name));

        const bool finalized = file::exists(file::join(directory, done_name));

        if (!manifest_ok && !has_events) {
            continue;
        }

        recording_info entry;
        entry.directory = directory;
        entry.name = name;

        const bool incompatible =
            !manifest_ok && manifest_has_incompatible_version(directory);

        if (manifest_ok) {
            entry.meta = meta;
        }

        if ((manifest_ok && !format_version_supported(meta.format_version)) ||
            incompatible) {
            entry.meta.name = name;
            entry.playable = false;
            entry.error = localized(keys::recordingErrorVersion);
        } else if (!manifest_ok || !finalized) {
            manifest repaired;
            std::string recover_error;

            if (finalize_recording(directory, name,
                                   manifest_ok ? &meta : nullptr, repaired,
                                   recover_error)) {
                entry.meta = std::move(repaired);

                engine::core::log_info(keys::logRecordingRecovered,
                                       name.c_str());
            } else {
                entry.playable = false;
                entry.error = localized(keys::recordingErrorCorrupt);

                engine::core::log_warning(keys::logRecordingFailed,
                                          recover_error.c_str());
            }
        } else {
            std::vector<event> journal;

            if (!read_events(file::join(directory, events_name), journal,
                             error)) {
                entry.playable = false;
                entry.error = localized(keys::recordingErrorOpen);

                engine::core::log_warning(keys::logRecordingLoadFailed,
                                          name.c_str(), error.c_str());
            }
        }

        entry.size_bytes = directory_size(directory);
        entries.push_back(std::move(entry));
    }

    std::sort(entries.begin(), entries.end(),
              [](const recording_info &left, const recording_info &right) {
                  if (left.meta.start_ms != right.meta.start_ms) {
                      return left.meta.start_ms > right.meta.start_ms;
                  }

                  return left.name < right.name;
              });

    return entries;
}

std::vector<recording_info>
short_recordings(const std::string &root,
                 const std::vector<std::string> &protected_directories) {
    std::vector<recording_info> victims;

    for (const std::string &name : subdirectory_names(root)) {
        const std::string directory = file::join(root, name);

        if (!is_directory(directory) ||
            !file::exists(file::join(directory, done_name))) {
            continue;
        }

        if (std::find(protected_directories.begin(),
                      protected_directories.end(),
                      directory) != protected_directories.end()) {
            continue;
        }

        manifest meta;
        std::string error;

        if (!read_manifest(directory, meta, error) ||
            meta.duration_ms >= short_recording_ms) {
            continue;
        }

        recording_info victim;
        victim.directory = directory;
        victim.name = name;
        victim.meta = std::move(meta);
        victims.push_back(std::move(victim));
    }

    return victims;
}

void prune_short_recordings(
    const std::string &root,
    const std::vector<std::string> &protected_directories) {
    for (const recording_info &victim :
         short_recordings(root, protected_directories)) {
        if (!file::remove_tree(victim.directory)) {
            continue;
        }

        engine::core::log_warning(keys::logRecordingPrunedShort,
                                  victim.name.c_str());
    }
}

bool entries_differ(const std::vector<recording_info> &left,
                    const std::vector<recording_info> &right) {
    return !std::ranges::equal(
        left, right,
        [](const recording_info &before, const recording_info &after) {
            return before.directory == after.directory &&
                   before.name == after.name &&
                   before.size_bytes == after.size_bytes &&
                   before.playable == after.playable &&
                   before.error == after.error &&
                   before.meta.start_ms == after.meta.start_ms &&
                   before.meta.recovered == after.meta.recovered;
        });
}

enum class operation_kind { Scan, Rename, Remove, Import, Export, PruneShort };

struct scan_job {
    std::atomic<bool> finished{false};
    bool ok = true;
    std::vector<recording_info> entries;
};

struct mutation_job {
    operation_kind type = operation_kind::Rename;
    std::atomic<bool> finished{false};
    std::string directory;
    std::string name;
    std::string target;
    std::vector<std::string> protected_directories;
    bool ok = false;
    bool refreshed = false;
    std::string error;
    std::vector<recording_info> entries;
};

struct queued_operation {
    operation_kind kind = operation_kind::Scan;
    std::string directory;
    std::string name;
    std::string target;
    std::vector<std::string> protected_directories;
};

bool fail_job(mutation_job &job, const std::string &detail,
              std::string_view fallback_key) {
    job.error = detail.empty() ? localized(fallback_key) : detail;
    return false;
}

bool fail_job(mutation_job &job, std::string_view text_key) {
    job.error = localized(text_key);
    return false;
}

std::string fallback_message(operation_kind type) {
    switch (type) {
    case operation_kind::Import:
        return localized(keys::packageErrorImport);
    case operation_kind::Export:
    case operation_kind::Rename:
        return localized(keys::packageErrorSave);
    default:
        return localized(keys::errFileOperation);
    }
}

bool name_taken(const std::string &root, const std::string &name,
                const std::string &own_directory) {
    for (const std::string &candidate : subdirectory_names(root)) {
        if (file::join(root, candidate) != own_directory &&
            SDL_strcasecmp(candidate.c_str(), name.c_str()) == 0) {
            return true;
        }
    }

    return false;
}

bool rename_recording(const std::string &root, mutation_job &job) {
    const std::string name = trim(job.target);

    if (name.empty()) {
        return fail_job(job, keys::errNameEmpty);
    }

    if (!valid_directory_name(name)) {
        return fail_job(job, keys::packageErrorFormat);
    }

    manifest meta;
    std::string error;

    if (!read_manifest(job.directory, meta, error)) {
        return fail_job(job, error, keys::recordingErrorOpen);
    }

    const bool same_name = SDL_strcasecmp(name.c_str(), job.name.c_str()) == 0;

    if (name_taken(root, name, job.directory)) {
        return fail_job(job, keys::packageErrorConflict);
    }

    if (!same_name) {
        const std::string target = file::join(root, name);

        if (!file::rename(job.directory, target)) {
            return fail_job(job, keys::packageErrorSave);
        }

        meta.name = name;

        if (!write_manifest(target, meta, error)) {
            file::rename(target, job.directory);
            return fail_job(job, error, keys::packageErrorSave);
        }

        return true;
    }

    meta.name = name;

    if (!write_manifest(job.directory, meta, error)) {
        return fail_job(job, error, keys::packageErrorSave);
    }

    return true;
}

bool import_recording(const std::string &root, mutation_job &job) {
    std::string imported_directory;
    std::string error;

    if (!import_archive(job.target, root, imported_directory, error)) {
        return fail_job(job, error, keys::packageErrorImport);
    }

    prune_recordings(root, imported_directory);
    return true;
}

void run_mutation(const std::string &root, mutation_job &job) {
    std::string error;

    switch (job.type) {
    case operation_kind::Rename:
        job.ok = rename_recording(root, job);
        break;
    case operation_kind::Remove:
        job.ok = file::remove_tree(job.directory);

        if (!job.ok) {
            fail_job(job, keys::errFileOperation);
        }

        break;
    case operation_kind::Import:
        job.ok = import_recording(root, job);
        break;
    case operation_kind::Export:
        job.ok = export_archive(job.directory, job.target, error);

        if (!job.ok) {
            fail_job(job, error, keys::packageErrorSave);
        }

        break;
    case operation_kind::PruneShort:
        prune_short_recordings(root, job.protected_directories);
        job.ok = true;
        break;
    case operation_kind::Scan:
        break;
    }

    if (!job.ok && job.type != operation_kind::PruneShort) {
        switch (job.type) {
        case operation_kind::Import:
        case operation_kind::Export:
            engine::core::log_warning(keys::logRecordingPackageFailed,
                                      job.target.c_str(), job.error.c_str());

            break;
        case operation_kind::Rename:
        case operation_kind::Remove:
        case operation_kind::Scan:
            engine::core::log_warning(keys::logRecordingFailed,
                                      job.error.c_str());

            break;
        case operation_kind::PruneShort:
            break;
        }
    }

    try {
        job.entries = scan_root(root);
        job.refreshed = true;
    } catch (const std::exception &exception) {
        engine::core::log_warning(keys::logRecordingFailed, exception.what());
    }
}

} // namespace

struct library::impl {
    std::string root;
    engine::core::task_pool *workers = nullptr;
    std::vector<recording_info> entries;
    std::deque<queued_operation> queue;
    std::deque<library_result> results;
    std::shared_ptr<scan_job> active_scan;
    std::shared_ptr<mutation_job> active_mutation;
    bool in_flight = false;
    bool scan_pending = false;
    bool changed = false;

    void push_result(bool ok, std::string message) {
        library_result result;
        result.ready = true;
        result.ok = ok;
        result.message = std::move(message);
        results.push_back(std::move(result));
    }

    void enqueue(operation_kind kind, std::size_t index, std::string target) {
        queued_operation operation;
        operation.kind = kind;

        if (kind != operation_kind::Import) {
            if (index >= entries.size()) {
                push_result(false, localized(keys::recordingErrorOpen));
                return;
            }

            operation.directory = entries[index].directory;
            operation.name = entries[index].name;
        }

        operation.target = std::move(target);
        queue.push_back(std::move(operation));
        start_next();
    }

    void queue_refresh() {
        if (scan_pending) {
            return;
        }

        scan_pending = true;

        queued_operation operation;
        operation.kind = operation_kind::Scan;
        queue.push_back(std::move(operation));

        start_next();
    }

    void queue_prune_short(std::vector<std::string> protected_directories) {
        queued_operation operation;
        operation.kind = operation_kind::PruneShort;
        operation.protected_directories = std::move(protected_directories);
        queue.push_back(std::move(operation));

        start_next();
    }

    template <typename job_type>
    bool submit_job(const std::shared_ptr<job_type> &job,
                    engine::core::task_pool::job work) {
        return workers->submit(std::move(work), [job]() {
            job->finished.store(true, std::memory_order_release);
        });
    }

    bool submit_scan() {
        auto job = std::make_shared<scan_job>();
        active_scan = job;
        in_flight = true;
        scan_pending = true;

        const std::string path = root;

        const bool submitted = submit_job(job, [job, path]() {
            try {
                job->entries = scan_root(path);
            } catch (const std::exception &error) {
                job->ok = false;

                engine::core::log_warning(keys::logRecordingFailed,
                                          error.what());
            }

            job->finished.store(true, std::memory_order_release);
        });

        if (!submitted) {
            active_scan.reset();
            in_flight = false;
            scan_pending = false;
        }

        return submitted;
    }

    bool submit_mutation(queued_operation operation) {
        auto job = std::make_shared<mutation_job>();
        job->type = operation.kind;
        job->directory = std::move(operation.directory);
        job->name = std::move(operation.name);
        job->target = std::move(operation.target);
        job->protected_directories = std::move(operation.protected_directories);
        active_mutation = job;
        in_flight = true;

        const std::string path = root;

        const bool submitted = submit_job(job, [job, path]() {
            try {
                run_mutation(path, *job);
            } catch (const std::exception &error) {
                job->ok = false;
                job->error = fallback_message(job->type);

                engine::core::log_warning(keys::logRecordingFailed,
                                          error.what());
            }

            job->finished.store(true, std::memory_order_release);
        });

        if (!submitted) {
            active_mutation.reset();
            in_flight = false;
            push_result(false, fallback_message(job->type));
        }

        return submitted;
    }

    void start_next() {
        while (!in_flight && !queue.empty()) {
            queued_operation operation = std::move(queue.front());
            queue.pop_front();

            const bool scan = operation.kind == operation_kind::Scan;

            const bool submitted =
                scan ? submit_scan() : submit_mutation(std::move(operation));

            if (submitted) {
                return;
            }
        }
    }

    void collect() {
        if (active_scan) {
            if (!active_scan->finished.load(std::memory_order_acquire)) {
                return;
            }

            workers->poll();

            if (active_scan->ok) {
                std::vector<recording_info> next =
                    std::move(active_scan->entries);

                if (!changed && entries_differ(entries, next)) {
                    changed = true;
                }

                entries = std::move(next);
            }

            active_scan.reset();
            in_flight = false;
            scan_pending = false;
            start_next();
            return;
        }

        if (!active_mutation ||
            !active_mutation->finished.load(std::memory_order_acquire)) {
            return;
        }

        workers->poll();

        if (active_mutation->refreshed) {
            std::vector<recording_info> next =
                std::move(active_mutation->entries);

            if (!changed && entries_differ(entries, next)) {
                changed = true;
            }

            entries = std::move(next);
        }

        if (active_mutation->type != operation_kind::PruneShort) {
            const bool ok = active_mutation->ok;

            std::string message;

            if (!ok) {
                message = active_mutation->error.empty()
                              ? fallback_message(active_mutation->type)
                              : std::move(active_mutation->error);
            }

            push_result(ok, std::move(message));
        }

        active_mutation.reset();
        in_flight = false;
        start_next();
    }
};

library::library(std::string root, engine::core::task_pool &workers)
    : impl_(std::make_unique<impl>()) {
    impl_->root = std::move(root);
    impl_->workers = &workers;
}

library::~library() = default;

void library::refresh() { impl_->queue_refresh(); }

void library::rename(std::size_t index, const std::string &new_name) {
    impl_->enqueue(operation_kind::Rename, index, new_name);
}

void library::remove(std::size_t index) {
    impl_->enqueue(operation_kind::Remove, index, {});
}

void library::import_package(const std::string &source) {
    impl_->enqueue(operation_kind::Import, 0, source);
}

void library::export_package(std::size_t index,
                             const std::string &destination) {
    impl_->enqueue(operation_kind::Export, index, destination);
}

void library::prune_short(std::vector<std::string> protected_directories) {
    impl_->queue_prune_short(std::move(protected_directories));
}

void library::update() {
    if (!impl_->in_flight) {
        impl_->start_next();
        return;
    }

    impl_->collect();
}

bool library::busy() const { return impl_->in_flight || !impl_->queue.empty(); }

bool library::scanning() const { return impl_->scan_pending; }

const std::vector<recording_info> &library::entries() const {
    return impl_->entries;
}

bool library::consume_changed() {
    if (!impl_->changed) {
        return false;
    }

    impl_->changed = false;
    return true;
}

library_result library::take_result() {
    if (impl_->results.empty()) {
        return {};
    }

    library_result result = std::move(impl_->results.front());
    impl_->results.pop_front();
    return result;
}

std::uint64_t total_bytes(const std::vector<recording_info> &entries) {
    std::uint64_t total = 0;

    for (const recording_info &entry : entries) {
        total += entry.size_bytes;
    }

    return total;
}

void prune_recordings(const std::string &root,
                      const std::string &keep_directory) {
    std::vector<recording_info> entries = scan_root(root);

    std::sort(entries.begin(), entries.end(),
              [](const recording_info &left, const recording_info &right) {
                  if (left.meta.start_ms != right.meta.start_ms) {
                      return left.meta.start_ms < right.meta.start_ms;
                  }

                  return left.name < right.name;
              });

    std::uint64_t total = total_bytes(entries);

    while (entries.size() > max_recordings || total > max_total_bytes) {
        std::size_t candidate = entries.size();

        for (std::size_t index = 0; index + 1 < entries.size(); ++index) {
            if (entries[index].directory == keep_directory) {
                continue;
            }

            candidate = index;
            break;
        }

        if (candidate == entries.size()) {
            break;
        }

        const recording_info &victim = entries[candidate];

        if (!file::remove_tree(victim.directory)) {
            break;
        }

        engine::core::log_warning(keys::logRecordingPruned,
                                  victim.name.c_str());

        total -= victim.size_bytes;

        entries.erase(entries.begin() + static_cast<std::ptrdiff_t>(candidate));
    }
}

void recover_recordings(const std::string &root) {
    for (const std::string &name : subdirectory_names(root)) {
        const std::string directory = file::join(root, name);

        SDL_PathInfo info;

        if (!SDL_GetPathInfo(directory.c_str(), &info) ||
            info.type != SDL_PATHTYPE_DIRECTORY) {
            continue;
        }

        if (!file::exists(file::join(directory, events_name))) {
            continue;
        }

        manifest meta;
        std::string error;

        const bool manifest_ok = read_manifest(directory, meta, error);

        if (!manifest_ok && manifest_has_incompatible_version(directory)) {
            continue;
        }

        if (manifest_ok && !format_version_supported(meta.format_version)) {
            continue;
        }

        if (manifest_ok && file::exists(file::join(directory, done_name))) {
            continue;
        }

        manifest repaired;
        std::string recover_error;

        if (finalize_recording(directory, name, manifest_ok ? &meta : nullptr,
                               repaired, recover_error)) {
            engine::core::log_info(keys::logRecordingRecovered, name.c_str());
        } else {
            engine::core::log_warning(keys::logRecordingFailed,
                                      recover_error.c_str());
        }
    }
}

} // namespace mano::game::recording
