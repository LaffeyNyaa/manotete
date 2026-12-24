#include "manotete/game/recording/package.h"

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

#include <SDL3/SDL.h>
#include <nlohmann/json.hpp>

#include "manotete/engine/platform/archive.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/paths.h"
#include "manotete/game/core/byte_cast.h"
#include "manotete/game/recording/paths.h"
#include "manotete/game/recording/recording_io.h"

namespace manotete::game::recording {
using recorder_detail::recorder_io;

namespace {
namespace fs = std::filesystem;

using json = nlohmann::ordered_json;
using archive_entry = engine::platform::archive::entry;
using engine::platform::file::file_io;
constexpr std::size_t manifest_limit = std::size_t{1} << 20U;
constexpr std::uint64_t max_package_bytes = 512ULL * 1024ULL * 1024ULL;

struct temp_file {
    temp_file() = default;

    explicit temp_file(std::string path) : file_path(std::move(path)) {}

    ~temp_file() {
        if (!file_path.empty()) {
            engine::platform::file::file_io::remove_quiet(file_path);
        }
    }

    temp_file(const temp_file &) = delete;
    temp_file &operator=(const temp_file &) = delete;
    temp_file(temp_file &&) = delete;
    temp_file &operator=(temp_file &&) = delete;

    void set(std::string path) { file_path = std::move(path); }

    /// Keeps the staged file at `path_`, which a successful rename moved away.
    void release() { file_path.clear(); }

    [[nodiscard]] const std::string &path() const { return file_path; }

    /// file_path is this file's deletion claim: only the destructor removes the
    /// file, and only a commit step hands the path over before that.
    std::string file_path;
};

struct temp_directory {
    explicit temp_directory(std::string path) : dir_path(std::move(path)) {}

    ~temp_directory() {
        if (!dir_path.empty()) {
            engine::platform::file::file_io::remove_tree_quiet(dir_path);
        }
    }

    temp_directory(const temp_directory &) = delete;
    temp_directory &operator=(const temp_directory &) = delete;
    temp_directory(temp_directory &&) = delete;
    temp_directory &operator=(temp_directory &&) = delete;

    /// Keeps the staged directory at `path_`, which a successful rename moved
    /// away.
    void release() { dir_path.clear(); }

    /// dir_path is this directory's deletion claim: only the destructor removes
    /// the tree, and only a commit step hands the path over before that.
    std::string dir_path;
};
enum class extract_status : std::uint8_t { Ok = 0, Invalid, Failed };

std::string temporary_path(std::string_view prefix) {
    return engine::platform::file::file_io::temp_path(
        engine::platform::file::join({
            .directory = engine::platform::paths::pref_directory(),
            .name = prefix,
        }));
}

std::string path_text(const fs::path &path) {
    const std::u8string text = path.generic_u8string();
    return {text.begin(), text.end()};
}

std::string relative_entry_name(const fs::path &path, const fs::path &base) {
    const fs::path relative = path.lexically_relative(base);

    if (relative.empty()) {
        return {};
    }

    return path_text(relative);
}

struct package_io1 {
    static bool add_file_entry(std::vector<archive_entry> &entries,
                               const std::string &name, const fs::path &path);

    static bool parse_import_manifest(const std::string &text,
                                      std::string &name);

    static bool extract_file(const archive_entry &item,
                             const std::string &target);

    static extract_status
    extract_entries(const std::vector<archive_entry> &entries,
                    const std::string &directory, bool &manifest_seen);
};

bool package_io1::add_file_entry(std::vector<archive_entry> &entries,
                                 const std::string &name,
                                 const fs::path &path) {
    try {
        entries.push_back({
            .name = name,
            .bytes = engine::platform::file::file_io::read(path_text(path)),
        });
    } catch (const std::exception &) {
        return false;
    }

    return true;
}

bool write_archive(const std::string &output, std::string_view directory) {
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
            ok = package_io1::add_file_entry(entries, name, entry.path());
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

bool duplicate_entry_names(const std::vector<archive_entry> &entries) {
    std::vector<std::string> names;
    names.reserve(entries.size());

    for (const archive_entry &item : entries) {
        std::string name = item.name;

        if (!name.empty() && name.back() == '/') {
            name.pop_back();
        }

        names.push_back(ascii_folded(std::move(name)));
    }

    std::ranges::sort(names);

    return std::ranges::adjacent_find(names) != names.end();
}

bool package_io1::parse_import_manifest(const std::string &text,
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

bool package_io1::extract_file(const archive_entry &item,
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
package_io1::extract_entries(const std::vector<archive_entry> &entries,
                             const std::string &directory,
                             bool &manifest_seen) {
    manifest_seen = false;

    for (const archive_entry &item : entries) {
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
        temp_file temporary(temporary_path(".manotete_uri_export_"));

        if (!write_archive(temporary.path(), directory)) {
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

    if (!write_archive(staged.path(), directory)) {
        return recorder_io::fail(error, engine::i18n::key::packageErrorSave);
    }

    if (!engine::platform::file::file_io::rename(
            {.source = staged.path(), .destination = output})) {
        return recorder_io::fail(error, engine::i18n::key::packageErrorSave);
    }

    staged.release();
    return true;
}

namespace {
struct entry_result {
    std::string recording;
    std::string error;
};

struct extract_result {
    std::string target;
    std::string error;
};

struct package_io2 {
    static bool read_import_entries(const std::string &source,
                                    temp_file &temporary,
                                    std::vector<archive_entry> &entries,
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

        const auto manifest =
            std::ranges::find_if(entries, [](const archive_entry &item) {
                return item.name == manifest_name;
            });

        if (manifest == entries.end() ||
            manifest->bytes.size() > manifest_limit) {
            return recorder_io::fail(result.error,
                                     engine::i18n::key::packageErrorFormat);
        }

        const std::string manifest_text(manifest->bytes.begin(),
                                        manifest->bytes.end());

        if (!package_io1::parse_import_manifest(manifest_text,
                                                result.recording) ||
            !valid_recording_name(result.recording)) {
            return recorder_io::fail(result.error,
                                     engine::i18n::key::packageErrorFormat);
        }

        return true;
    }

    static bool extract_import(const std::string &root,
                               const std::string &recording,
                               const std::vector<archive_entry> &entries,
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
            package_io1::extract_entries(entries, staging, manifest_seen);

        if (status != extract_status::Ok) {
            return recorder_io::fail(
                result.error, status == extract_status::Invalid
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
};
} // namespace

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

    if (!package_io2::read_import_entries(source, temporary, entries, entry)) {
        error = entry.error;
        return false;
    }

    extract_result extracted;

    if (!package_io2::extract_import(root, entry.recording, entries,
                                     extracted)) {
        error = extracted.error;
        return false;
    }

    imported_directory = extracted.target;
    return true;
}
} // namespace manotete::game::recording
