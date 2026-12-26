#include "manotete/game/recording/package_archive.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <ios>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/archive.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/paths.h"
#include "manotete/game/core/byte_cast.h"
#include "manotete/game/recording/paths.h"
#include "manotete/game/recording/recording_io.h"
#include "manotete/game/recording/temp_directory.h"
#include "manotete/game/recording/temp_file.h"

namespace manotete::game::recording::detail {
using recorder_detail::recorder_io;

namespace {
namespace fs = std::filesystem;

using json = nlohmann::ordered_json;
using engine::platform::file::file_io;
constexpr std::size_t manifest_limit = std::size_t{1} << 20U;
constexpr std::uint64_t max_package_bytes = 512ULL * 1024ULL * 1024ULL;

bool safe_entry_name(const std::string &name) {
    if (name.empty() || name == "." || name == "..") {
        return false;
    }

    if (name.find('/') != std::string::npos ||
        name.find('\\') != std::string::npos ||
        name.find(':') != std::string::npos ||
        name.find('\0') != std::string::npos) {
        return false;
    }

    return true;
}

bool valid_recording_name(const std::string &name) {
    if (!safe_entry_name(name)) {
        return false;
    }

    try {
        return engine::platform::archive::archive_io::safe_relative(name);
    } catch (const std::exception &) {
        return false;
    }
}

bool valid_archive_name(const std::string &name) {
    if (name.find('\\') != std::string::npos ||
        name.find('\0') != std::string::npos) {
        return false;
    }

    try {
        return engine::platform::archive::archive_io::safe_relative(name);
    } catch (const std::exception &) {
        return false;
    }
}

std::string ascii_folded(std::string name) {
    std::ranges::transform(name, name.begin(), [](unsigned char letter) {
        return static_cast<char>(
            letter >= 'A' && letter <= 'Z' ? letter + ('a' - 'A') : letter);
    });

    return name;
}

bool duplicate_entry_names(const std::vector<package_archive::entry> &entries) {
    std::vector<std::string> names;
    names.reserve(entries.size());

    for (const package_archive::entry &item : entries) {
        std::string name = item.name;

        if (!name.empty() && name.back() == '/') {
            name.pop_back();
        }

        names.push_back(ascii_folded(std::move(name)));
    }

    std::ranges::sort(names);

    return std::ranges::adjacent_find(names) != names.end();
}
} // namespace

std::string package_archive::temporary_path(std::string_view prefix) {
    return engine::platform::file::file_io::temp_path(
        engine::platform::file::join({
            .directory = engine::platform::paths::pref_directory(),
            .name = prefix,
        }));
}

bool package_archive::add_file_entry(std::vector<entry> &entries,
                                     const std::string &name,
                                     const fs::path &path) {
    try {
        const std::u8string text = path.generic_u8string();
        const std::string file_path{text.begin(), text.end()};

        entries.push_back({
            .name = name,
            .bytes = engine::platform::file::file_io::read(file_path),
        });
    } catch (const std::exception &) {
        return false;
    }

    return true;
}

bool package_archive::parse_import_manifest(const std::string &text,
                                            std::string &name) {
    const json root = json::parse(text, nullptr, false);

    if (root.is_discarded() || !root.is_object()) {
        return false;
    }

    const auto version = root.find("format_version");

    if (version == root.end() || !version->is_number_integer()) {
        return false;
    }

    if (!format_version_supported(
            static_cast<int>(version->get<std::int64_t>()))) {
        return false;
    }

    const auto recording = root.find("name");

    if (recording == root.end() || !recording->is_string()) {
        return false;
    }

    name = recording->get<std::string>();
    return true;
}

bool package_archive::read_import_entries(const std::string &source,
                                          temp_file &temporary,
                                          std::vector<entry> &entries,
                                          entry_result &result) {
    if (source.empty()) {
        return recorder_io::fail(result.error,
                                 engine::i18n::key::packageErrorOpen);
    }

    std::string local = source;

    if (engine::platform::file::file_io::is_content_uri(source)) {
        temporary.set(temporary_path(".manotete_uri_import_"));

        if (!engine::platform::file::file_io::copy_stream(
                {.source = source, .destination = temporary.path()})) {
            return recorder_io::fail(result.error,
                                     engine::i18n::key::packageErrorOpen);
        }

        local = temporary.path();
    }

    const std::optional<std::size_t> archive_size =
        engine::platform::file::file_io::size(local);

    if (!archive_size) {
        return recorder_io::fail(result.error,
                                 engine::i18n::key::packageErrorOpen);
    }

    if (static_cast<std::uint64_t>(*archive_size) > max_package_bytes) {
        return recorder_io::fail(result.error,
                                 engine::i18n::key::packageErrorImport);
    }

    if (!engine::platform::archive::archive_io::read(local, entries)) {
        return recorder_io::fail(result.error,
                                 engine::i18n::key::packageErrorOpen);
    }

    if (duplicate_entry_names(entries)) {
        return recorder_io::fail(result.error,
                                 engine::i18n::key::packageErrorFormat);
    }

    const auto manifest = std::ranges::find_if(
        entries, [](const entry &item) { return item.name == manifest_name; });

    if (manifest == entries.end() || manifest->bytes.size() > manifest_limit) {
        return recorder_io::fail(result.error,
                                 engine::i18n::key::packageErrorFormat);
    }

    const std::string manifest_text(manifest->bytes.begin(),
                                    manifest->bytes.end());

    if (!parse_import_manifest(manifest_text, result.recording) ||
        !valid_recording_name(result.recording)) {
        return recorder_io::fail(result.error,
                                 engine::i18n::key::packageErrorFormat);
    }

    return true;
}

bool package_archive::extract_import(const std::string &root,
                                     const std::string &recording,
                                     const std::vector<entry> &entries,
                                     extract_result &result) {
    std::error_code code;
    fs::create_directories(file_io::native_path(root), code);

    if (code) {
        return recorder_io::fail(result.error,
                                 engine::i18n::key::packageErrorImport);
    }

    // Creating the directory is the only way to reserve its name: a second
    // window importing the same package takes the next counter instead of
    // extracting into the recording this one is building.
    const std::string unique = claim_recording_directory(root, recording);

    if (unique.empty()) {
        return recorder_io::fail(result.error,
                                 engine::i18n::key::packageErrorImport);
    }

    result.target =
        engine::platform::file::join({.directory = root, .name = unique});

    const std::string staging =
        engine::platform::file::file_io::temp_path(result.target);

    fs::create_directories(file_io::native_path(staging), code);

    if (code) {
        return recorder_io::fail(result.error,
                                 engine::i18n::key::packageErrorImport);
    }

    temp_directory staged(staging);

    bool manifest_seen = false;

    const extract_status status =
        extract_entries(entries, staging, manifest_seen);

    if (status != extract_status::Ok) {
        return recorder_io::fail(result.error,
                                 status == extract_status::Invalid
                                     ? engine::i18n::key::packageErrorFormat
                                     : engine::i18n::key::packageErrorImport);
    }

    if (!manifest_seen) {
        return recorder_io::fail(result.error,
                                 engine::i18n::key::packageErrorFormat);
    }

    std::error_code rename_code;

    // The reservation is released only now: a rename onto a directory that
    // still exists fails on Windows, and an importer that lost the name in
    // the meantime reports instead of overwriting what won it.
    engine::platform::file::file_io::remove_tree_quiet(result.target);

    fs::rename(file_io::native_path(staging),
               file_io::native_path(result.target), rename_code);

    if (rename_code) {
        return recorder_io::fail(result.error,
                                 engine::i18n::key::packageErrorImport);
    }

    staged.release();
    return true;
}

bool package_archive::extract_file(const entry &item,
                                   const std::string &target) {
    const fs::path target_path = file_io::native_path(target);

    std::error_code code;

    if (!target_path.parent_path().empty()) {
        fs::create_directories(target_path.parent_path(), code);

        if (code) {
            return false;
        }
    }

    std::ofstream stream(target_path,
                         static_cast<std::ios_base::openmode>(
                             static_cast<std::uint64_t>(std::ios::binary) |
                             static_cast<std::uint64_t>(std::ios::trunc)));

    if (!stream.is_open()) {
        return false;
    }

    stream.write(core::as_chars(item.bytes.data()),
                 static_cast<std::streamsize>(item.bytes.size()));

    if (!stream) {
        return false;
    }

    stream.close();
    return static_cast<bool>(stream);
}

extract_status
package_archive::extract_entries(const std::vector<entry> &entries,
                                 const std::string &directory,
                                 bool &manifest_seen) {
    manifest_seen = false;

    for (const entry &item : entries) {
        std::string name = item.name;

        if (name.empty()) {
            return extract_status::Invalid;
        }

        const bool directory_entry = name.back() == '/';

        if (directory_entry) {
            name.pop_back();
        }

        if (!valid_archive_name(name)) {
            return extract_status::Invalid;
        }

        const std::string target = engine::platform::file::join(
            {.directory = directory, .name = name});

        if (directory_entry) {
            std::error_code code;
            fs::create_directories(file_io::native_path(target), code);

            if (code) {
                return extract_status::Failed;
            }

            continue;
        }

        if (name == manifest_name) {
            if (item.bytes.size() > manifest_limit) {
                return extract_status::Invalid;
            }

            manifest_seen = true;
        }

        if (!extract_file(item, target)) {
            return extract_status::Failed;
        }
    }

    return extract_status::Ok;
}
} // namespace manotete::game::recording::detail
