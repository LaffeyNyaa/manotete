#include "mano/game/recording/library_worker.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "mano/engine/core/log.h"
#include "mano/engine/i18n/locale.h"
#include "mano/engine/platform/file.h"

#include "mano/game/net/protocol.h"
#include "mano/game/recording/event.h"
#include "mano/game/recording/journal.h"
#include "mano/game/recording/manifest.h"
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

/** One recording the retention limits weigh, carrying the directory size
    measured here so the ordinary list scan never has to walk a recording. */
struct prune_candidate {
    recording_info info;
    std::uint64_t size = 0;
};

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

/** Turns an interrupted recording directory into a finalized one. The journal
    holds every event and the partial manifest keeps whatever the session that
    crashed already wrote. */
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

    if (!file::write_text(file::join(directory, done_name),
                          std::string_view{})) {
        return fail_text(error, {}, keys::packageErrorSave);
    }

    out = std::move(repaired);
    return true;
}

std::vector<recording_info>
short_recordings(const std::string &root,
                 const std::vector<std::string> &protected_directories) {
    std::vector<recording_info> victims;

    for (const std::string &name :
         file::entries(root, "*", file::entry_filter::Directories)) {
        const std::string directory = file::join(root, name);

        if (!file::exists(file::join(directory, done_name))) {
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

} // namespace

std::vector<recording_info> scan_root(const std::string &root) {
    std::vector<recording_info> entries;

    for (const std::string &name :
         file::entries(root, "*", file::entry_filter::Directories)) {
        const std::string directory = file::join(root, name);

        manifest meta;
        std::string error;

        const bool manifest_ok = read_manifest(directory, meta, error);

        if (!manifest_ok && !file::exists(file::join(directory, events_name))) {
            continue;
        }

        const bool finalized = file::exists(file::join(directory, done_name));

        recording_info entry;
        entry.directory = directory;
        entry.name = name;

        if (manifest_ok) {
            entry.meta = meta;
        }

        if (!manifest_ok && manifest_has_incompatible_version(directory)) {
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
        }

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

void prune_recordings(const std::string &root,
                      const std::string &keep_directory) {
    std::vector<recording_info> entries = scan_root(root);
    std::vector<prune_candidate> candidates;

    for (recording_info &entry : entries) {
        prune_candidate candidate;
        candidate.size = directory_size(entry.directory);
        candidate.info = std::move(entry);
        candidates.push_back(std::move(candidate));
    }

    std::sort(candidates.begin(), candidates.end(),
              [](const prune_candidate &left, const prune_candidate &right) {
                  if (left.info.meta.start_ms != right.info.meta.start_ms) {
                      return left.info.meta.start_ms < right.info.meta.start_ms;
                  }

                  return left.info.name < right.info.name;
              });

    std::uint64_t total = 0;

    for (const prune_candidate &candidate : candidates) {
        total += candidate.size;
    }

    while (candidates.size() > max_recordings || total > max_total_bytes) {
        std::size_t victim = candidates.size();

        for (std::size_t index = 0; index + 1 < candidates.size(); ++index) {
            if (candidates[index].info.directory == keep_directory) {
                continue;
            }

            victim = index;
            break;
        }

        if (victim == candidates.size()) {
            break;
        }

        if (!file::remove_tree(candidates[victim].info.directory)) {
            break;
        }

        engine::core::log_warning(keys::logRecordingPruned,
                                  candidates[victim].info.name.c_str());

        total -= candidates[victim].size;

        candidates.erase(candidates.begin() +
                         static_cast<std::ptrdiff_t>(victim));
    }
}

void recover_recordings(const std::string &root) {
    for (const std::string &name :
         file::entries(root, "*", file::entry_filter::Directories)) {
        const std::string directory = file::join(root, name);

        if (!file::exists(file::join(directory, events_name))) {
            continue;
        }

        manifest meta;
        std::string error;

        const bool manifest_ok = read_manifest(directory, meta, error);

        if (!manifest_ok && manifest_has_incompatible_version(directory)) {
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
