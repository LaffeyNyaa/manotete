#include "manotete/game/recording/package.h"

#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "manotete/engine/platform/archive.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/recording/package_archive.h"
#include "manotete/game/recording/recording_io.h"
#include "manotete/game/recording/temp_file.h"

namespace manotete::game::recording {
namespace {
using entry_result = package_archive::entry_result;
using extract_result = package_archive::extract_result;

namespace fs = std::filesystem;

using archive_entry = engine::platform::archive::entry;
using engine::platform::file::file_io;

std::string relative_entry_name(const fs::path &path, const fs::path &base) {
    const fs::path relative = path.lexically_relative(base);

    if (relative.empty()) {
        return {};
    }

    return file_io::generic_utf8_path(relative);
}

class package_writer {
  public:
    static bool write_archive(const std::string &output,
                              std::string_view directory);
};

bool package_writer::write_archive(const std::string &output,
                                   std::string_view directory) {
    std::vector<archive_entry> entries;
    const fs::path base = file_io::native_path(std::string(directory));

    std::error_code code;

    fs::recursive_directory_iterator iterator(
        base, fs::directory_options::skip_permission_denied, code);

    if (code) {
        return false;
    }

    const fs::recursive_directory_iterator end;
    bool ok = true;

    while (iterator != end) {
        const fs::directory_entry &entry = *iterator;
        const std::string name = relative_entry_name(entry.path(), base);

        if (name.empty()) {
            ok = false;
            break;
        }

        std::error_code type_code;
        const bool regular = entry.is_regular_file(type_code);

        if (type_code) {
            ok = false;
            break;
        }

        if (regular) {
            ok = package_archive::add_file_entry(entries, name, entry.path());
        } else if (entry.is_directory(type_code)) {
            entries.push_back({.name = name + '/', .bytes = {}});
        }

        if (type_code || !ok) {
            ok = false;
            break;
        }

        iterator.increment(code);

        if (code) {
            ok = false;
            break;
        }
    }

    if (!ok) {
        return false;
    }

    return engine::platform::archive::archive_io::write(output, entries);
}
} // namespace

bool package_ops::export_archive(const export_request &request,
                                 std::string &error) {
    const std::string directory(request.directory);
    const std::string output(request.output);

    error.clear();

    std::error_code code;

    if (directory.empty() || output.empty() ||
        !fs::is_directory(file_io::native_path(directory), code) || code) {
        return recorder_io::fail(error, engine::i18n::key::packageErrorOpen);
    }

    if (engine::platform::file::file_io::is_content_uri(output)) {
        temp_file temporary(
            package_archive::temporary_path(".manotete_uri_export_"));

        if (!package_writer::write_archive(temporary.path(), directory)) {
            return recorder_io::fail(error,
                                     engine::i18n::key::packageErrorSave);
        }

        if (!engine::platform::file::file_io::copy_stream(
                {.source = temporary.path(), .destination = output})) {
            return recorder_io::fail(error,
                                     engine::i18n::key::packageErrorSave);
        }

        return true;
    }

    const fs::path output_path = file_io::native_path(output);

    if (!output_path.parent_path().empty()) {
        fs::create_directories(output_path.parent_path(), code);

        if (code) {
            return recorder_io::fail(error,
                                     engine::i18n::key::packageErrorSave);
        }
    }

    temp_file staged(engine::platform::file::file_io::temp_path(output));

    if (!package_writer::write_archive(staged.path(), directory)) {
        return recorder_io::fail(error, engine::i18n::key::packageErrorSave);
    }

    if (!engine::platform::file::file_io::rename(
            {.source = staged.path(), .destination = output})) {
        return recorder_io::fail(error, engine::i18n::key::packageErrorSave);
    }

    staged.release();
    return true;
}

bool package_ops::import_archive(const import_request &request,
                                 import_result &result) {
    const std::string source(request.source);
    const std::string root(request.root);
    std::string &error = result.error;
    std::string &imported_directory = result.imported_directory;

    error.clear();
    imported_directory.clear();

    if (root.empty()) {
        return recorder_io::fail(error, engine::i18n::key::packageErrorOpen);
    }

    temp_file temporary;
    std::vector<archive_entry> entries;
    entry_result entry;

    if (!package_archive::read_import_entries(source, temporary, entries,
                                              entry)) {
        error = entry.error;
        return false;
    }

    extract_result extracted;

    if (!package_archive::extract_import(root, entry.recording, entries,
                                         extracted)) {
        error = extracted.error;
        return false;
    }

    imported_directory = extracted.target;
    return true;
}
} // namespace manotete::game::recording
