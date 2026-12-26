#include "manotete/game/recording/recording_mutation.h"

#include <algorithm>
#include <exception>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/utf8.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/recording/manifest.h"
#include "manotete/game/recording/package.h"
#include "manotete/game/recording/paths.h"
#include "manotete/game/recording/recorder.h"

namespace manotete::game::recording::detail {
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
} // namespace

bool recording_mutation::fail_job(mutation_job &job, const std::string &detail,
                                  std::string_view fallback_key) {
    job.error = detail.empty() ? localized(fallback_key) : detail;
    return false;
}

bool recording_mutation::fail_job(mutation_job &job,
                                  std::string_view text_key) {
    job.error = localized(text_key);
    return false;
}

bool recording_mutation::name_taken(const std::string &root,
                                    const std::string &name,
                                    const std::string &own_directory) {
    return std::ranges::any_of(
        file::file_io::entries(root, "*", file::entry_filter::All),
        [&](const std::string &candidate) {
            return file::join({.directory = root, .name = candidate}) !=
                       own_directory &&
                   SDL_strcasecmp(candidate.c_str(), name.c_str()) == 0;
        });
}

bool recording_mutation::discard_recording(const std::string &root,
                                           const std::string &directory) {
    const bool trashed =
        trash_recording({.root = root, .directory = directory});

    if (!trashed && !file::file_io::remove_tree_quiet(directory)) {
        return false;
    }

    sweep_trash(root);
    return true;
}

bool recording_mutation::rename_recording(const std::string &root,
                                          mutation_job &job) {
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

    const std::string target = file::join({.directory = root, .name = name});

    // A case-insensitive filesystem resolves the target to the folder being
    // renamed, so that one is staged through a temporary sibling first.
    const bool case_only = SDL_strcasecmp(name.c_str(), job.name.c_str()) == 0;

    const std::string staged =
        case_only ? file::file_io::temp_path(target) : target;

    if (!file::file_io::rename(
            {.source = job.directory, .destination = staged})) {
        return fail_job(job, keys::packageErrorSave);
    }

    if (case_only &&
        !file::file_io::rename({.source = staged, .destination = target})) {
        file::file_io::rename({.source = staged, .destination = job.directory});
        return fail_job(job, keys::packageErrorSave);
    }

    meta.name = name;

    if (!manifest_io::write_manifest(target, meta, error)) {
        if (case_only) {
            file::file_io::rename({.source = target, .destination = staged});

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

bool recording_mutation::import_recording(const std::string &root,
                                          mutation_job &job) {
    import_result outcome;

    if (!package_ops::import_archive({.source = job.target, .root = root},
                                     outcome)) {
        return fail_job(job, outcome.error, keys::packageErrorImport);
    }

    prune_recordings(root, outcome.imported_directory);
    return true;
}
} // namespace manotete::game::recording::detail
