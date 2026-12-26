#include <exception>
#include <string>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/recording/library_worker.h"
#include "manotete/game/recording/package.h"
#include "manotete/game/recording/recording_mutation.h"

namespace manotete::game::recording {
namespace {
namespace keys = engine::i18n::key;
using detail::recording_mutation;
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
        job.ok = recording_mutation::rename_recording(root, job);
        break;
    case operation_kind::Remove:
        job.ok = recording_mutation::discard_recording(root, job.directory);

        if (!job.ok) {
            recording_mutation::fail_job(job, keys::errFileOperation);
        }

        break;
    case operation_kind::Import:
        job.ok = recording_mutation::import_recording(root, job);
        break;
    case operation_kind::Export:
        job.ok = package_ops::export_archive(
            {.directory = job.directory, .output = job.target}, error);

        if (!job.ok) {
            recording_mutation::fail_job(job, error, keys::packageErrorSave);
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
