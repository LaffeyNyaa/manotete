#include <algorithm>
#include <cstddef>
#include <exception>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/utf8.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/recording/library_worker.h"
#include "manotete/game/recording/manifest.h"
#include "manotete/game/recording/package.h"
#include "manotete/game/recording/paths.h"
#include "manotete/game/recording/recorder.h"

namespace manotete::game::recording {
namespace {
namespace file = engine::platform::file;
namespace keys = engine::i18n::key;

bool valid_directory_name(const std::string &name) {
    if (name.empty() || name == "." || name == "..") {
        return false;
    }

    return name.find('/') == std::string::npos &&
           name.find('\\') == std::string::npos;
}

bool discard_recording(const std::string &root, const std::string &directory) {
    const bool trashed =
        trash_recording({.root = root, .directory = directory});

    if (!trashed && !file::file_io::remove_tree_quiet(directory)) {
        return false;
    }

    sweep_trash(root);
    return true;
}

struct library_operations_io {
    static bool fail_job(mutation_job &job, const std::string &detail,
                         std::string_view fallback_key) {
        job.error = detail.empty() ? localized(fallback_key) : detail;
        return false;
    }

    static bool fail_job(mutation_job &job, std::string_view text_key) {
        job.error = localized(text_key);
        return false;
    }

    static bool name_taken(const std::string &root, const std::string &name,
                           const std::string &own_directory) {
        return std::ranges::any_of(
            file::file_io::entries(root, "*", file::entry_filter::All),
            [&](const std::string &candidate) {
                return file::join({.directory = root, .name = candidate}) !=
                           own_directory &&
                       SDL_strcasecmp(candidate.c_str(), name.c_str()) == 0;
            });
    }

    static bool rename_recording(const std::string &root, mutation_job &job) {
        const std::string name{engine::core::trim_ascii(job.target)};

        if (name.empty()) {
            return fail_job(job, keys::errNameEmpty);
        }

        if (!valid_directory_name(name)) {
            return fail_job(job, keys::packageErrorFormat);
        }

        manifest meta;
        std::string error;

        if (!manifest_io::read_manifest(job.directory, meta, error)) {
            return fail_job(job, error, keys::recordingErrorOpen);
        }

        if (name_taken(root, name, job.directory)) {
            return fail_job(job, keys::packageErrorConflict);
        }

        if (name == job.name) {
            meta.name = name;

            if (!manifest_io::write_manifest(job.directory, meta, error)) {
                return fail_job(job, error, keys::packageErrorSave);
            }

            return true;
        }

        const std::string target =
            file::join({.directory = root, .name = name});

        // A case-insensitive filesystem resolves the target to the folder being
        // renamed, so that one is staged through a temporary sibling first.
        const bool case_only =
            SDL_strcasecmp(name.c_str(), job.name.c_str()) == 0;

        const std::string staged =
            case_only ? file::file_io::temp_path(target) : target;

        if (!file::file_io::rename(
                {.source = job.directory, .destination = staged})) {
            return fail_job(job, keys::packageErrorSave);
        }

        if (case_only &&
            !file::file_io::rename({.source = staged, .destination = target})) {
            file::file_io::rename(
                {.source = staged, .destination = job.directory});

            return fail_job(job, keys::packageErrorSave);
        }

        meta.name = name;

        if (!manifest_io::write_manifest(target, meta, error)) {
            if (case_only) {
                file::file_io::rename(
                    {.source = target, .destination = staged});

                file::file_io::rename(
                    {.source = staged, .destination = job.directory});
            } else {
                file::file_io::rename(
                    {.source = target, .destination = job.directory});
            }

            return fail_job(job, error, keys::packageErrorSave);
        }

        return true;
    }

    static bool import_recording(const std::string &root, mutation_job &job) {
        import_result outcome;

        if (!package_ops::import_archive({.source = job.target, .root = root},
                                         outcome)) {
            return fail_job(job, outcome.error, keys::packageErrorImport);
        }

        prune_recordings(root, outcome.imported_directory);
        return true;
    }
};
} // namespace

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

void library_ops::run_mutation(const std::string &root, mutation_job &job) {
    std::string error;

    switch (job.type) {
    case operation_kind::Rename:
        job.ok = library_operations_io::rename_recording(root, job);
        break;
    case operation_kind::Remove:
        job.ok = discard_recording(root, job.directory);

        if (!job.ok) {
            library_operations_io::fail_job(job, keys::errFileOperation);
        }

        break;
    case operation_kind::Import:
        job.ok = library_operations_io::import_recording(root, job);
        break;
    case operation_kind::Export:
        job.ok = package_ops::export_archive(
            {.directory = job.directory, .output = job.target}, error);

        if (!job.ok) {
            library_operations_io::fail_job(job, error, keys::packageErrorSave);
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
        job.entries = library_ops::scan_root(root);
        job.refreshed = true;
    } catch (const std::exception &exception) {
        engine::core::log_warning(keys::logRecordingFailed, exception.what());
    }
}
} // namespace manotete::game::recording
