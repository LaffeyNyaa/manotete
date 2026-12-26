#include <string>
#include <vector>

#include "manotete/engine/platform/archive.h"
#include "manotete/engine/platform/archive_format.h"
#include "manotete/engine/platform/failure_queue.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/zip_container_writer.h"
#include "manotete/engine/platform/zip_writer.h"

namespace manotete::engine::platform::archive::detail {
bool zip_writer::write_zip(const std::string &path,
                           const std::vector<entry> &entries) {
    if (entries.size() > max_written_entries) {
        file::failure_queue::record_failure(
            file::file_operation::Write, path,
            "too many archive entries, ZIP64 is unsupported");

        return false;
    }

    const std::string staged = file::file_io::temp_path(path);
    std::string failure;
    bool written = false;

    {
        zip_container_writer writer(staged);

        if (writer.valid()) {
            written = true;

            for (const entry &item : entries) {
                if (!writer.add(item)) {
                    written = false;
                    break;
                }
            }

            if (written) {
                written = writer.finish();
            }
        }

        failure = writer.failure();
    }

    if (!written) {
        file::file_io::remove_quiet(staged);

        file::failure_queue::record_failure(
            file::file_operation::Write, path,
            failure.empty() ? std::string("write archive") : failure);

        return false;
    }

    // Staged next to the target and renamed over it, so an interrupted write
    // keeps the previous archive instead of truncating it.
    if (!file::file_io::rename({.source = staged, .destination = path})) {
        file::file_io::remove_quiet(staged);

        file::failure_queue::record_failure(file::file_operation::Write, path,
                                            "replace archive");

        return false;
    }

    return true;
}
} // namespace manotete::engine::platform::archive::detail
