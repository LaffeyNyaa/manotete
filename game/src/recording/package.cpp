#include "mano/game/recording/package.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <random>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "mano/engine/i18n/locale.h"
#include "mano/engine/platform/archive.h"
#include "mano/engine/platform/file.h"
#include "mano/engine/platform/paths.h"

#include "mano/game/recording/paths.h"

namespace mano::game::recording {

namespace {

namespace fs = std::filesystem;

using json = nlohmann::ordered_json;
using archive_entry = engine::platform::archive::entry;
using engine::platform::file::native_path;

constexpr std::size_t chunk_size = 1u << 20;
constexpr std::size_t manifest_limit = 1u << 20;

class temp_file {
  public:
    temp_file() = default;

    explicit temp_file(std::string path) : path_(std::move(path)) {}

    ~temp_file() {
        if (!path_.empty()) {
            engine::platform::file::remove(path_);
        }
    }

    temp_file(const temp_file &) = delete;
    temp_file &operator=(const temp_file &) = delete;

    void set(std::string path) { path_ = std::move(path); }

    const std::string &path() const { return path_; }

  private:
    std::string path_;
};

enum class extract_status { Ok = 0, Invalid, Failed };

bool fail(std::string &error, std::string_view key) {
    error = std::string(engine::i18n::tr(key));
    return false;
}

bool is_content_uri(const std::string &path) {
    return path.rfind("content://", 0) == 0;
}

std::string random_token() {
    std::random_device device;
    return std::to_string(device()) + std::to_string(device());
}

std::string temporary_path(std::string_view prefix) {
    return engine::platform::file::join(engine::platform::pref_directory(),
                                        std::string(prefix) + random_token());
}

std::string path_text(const fs::path &path) {
    const std::u8string text = path.generic_u8string();

    return std::string(reinterpret_cast<const char *>(text.data()),
                       text.size());
}

std::string relative_entry_name(const fs::path &path, const fs::path &base) {
    const fs::path relative = path.lexically_relative(base);

    if (relative.empty()) {
        return {};
    }

    return path_text(relative);
}

bool add_file_entry(std::vector<archive_entry> &entries,
                    const std::string &name, const fs::path &path) {
    try {
        entries.push_back(
            {name, engine::platform::file::read(path_text(path))});
    } catch (const std::exception &) {
        return false;
    }

    return true;
}

bool write_archive(const std::string &output, const std::string &directory) {
    std::vector<archive_entry> entries;
    const fs::path base = native_path(directory);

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
            ok = add_file_entry(entries, name, entry.path());
        } else if (entry.is_directory(type_code)) {
            entries.push_back({name + '/', {}});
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

    return engine::platform::archive::write(output, entries);
}

bool parse_import_manifest(const std::string &text, std::string &name) {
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
        return engine::platform::archive::safe_relative(name);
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
        return engine::platform::archive::safe_relative(name);
    } catch (const std::exception &) {
        return false;
    }
}

bool extract_file(const archive_entry &item, const std::string &target) {
    const fs::path target_path = native_path(target);

    std::error_code code;

    if (!target_path.parent_path().empty()) {
        fs::create_directories(target_path.parent_path(), code);

        if (code) {
            return false;
        }
    }

    std::ofstream stream(target_path, std::ios::binary | std::ios::trunc);

    if (!stream.is_open()) {
        return false;
    }

    std::size_t offset = 0;

    while (offset < item.bytes.size()) {
        const std::size_t take =
            std::min(chunk_size, item.bytes.size() - offset);

        stream.write(reinterpret_cast<const char *>(item.bytes.data() + offset),
                     static_cast<std::streamsize>(take));

        if (!stream) {
            return false;
        }

        offset += take;
    }

    stream.close();
    return static_cast<bool>(stream);
}

extract_status extract_entries(const std::vector<archive_entry> &entries,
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

        const std::string target =
            engine::platform::file::join(directory, name);

        if (directory_entry) {
            std::error_code code;
            fs::create_directories(native_path(target), code);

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

bool export_archive(const std::string &directory, const std::string &output,
                    std::string &error) {
    error.clear();

    std::error_code code;

    if (directory.empty() || output.empty() ||
        !fs::is_directory(native_path(directory), code) || code) {
        return fail(error, engine::i18n::key::packageErrorOpen);
    }

    if (is_content_uri(output)) {
        temp_file temporary(temporary_path(".mano_uri_export_"));

        if (!write_archive(temporary.path(), directory)) {
            return fail(error, engine::i18n::key::packageErrorSave);
        }

        if (!engine::platform::file::copy_stream(temporary.path(), output)) {
            return fail(error, engine::i18n::key::packageErrorSave);
        }

        return true;
    }

    const fs::path output_path = native_path(output);

    if (!output_path.parent_path().empty()) {
        fs::create_directories(output_path.parent_path(), code);

        if (code) {
            return fail(error, engine::i18n::key::packageErrorSave);
        }
    }

    if (!write_archive(output, directory)) {
        engine::platform::file::remove(output);
        return fail(error, engine::i18n::key::packageErrorSave);
    }

    return true;
}

bool import_archive(const std::string &source, const std::string &root,
                    std::string &imported_directory, std::string &error) {
    error.clear();
    imported_directory.clear();

    if (source.empty() || root.empty()) {
        return fail(error, engine::i18n::key::packageErrorOpen);
    }

    temp_file temporary;
    std::string local = source;

    if (is_content_uri(source)) {
        temporary.set(temporary_path(".mano_uri_import_"));

        if (!engine::platform::file::copy_stream(source, temporary.path())) {
            return fail(error, engine::i18n::key::packageErrorOpen);
        }

        local = temporary.path();
    }

    std::vector<archive_entry> entries;

    if (!engine::platform::archive::read(local, entries)) {
        return fail(error, engine::i18n::key::packageErrorOpen);
    }

    const auto manifest = std::find_if(
        entries.begin(), entries.end(),
        [](const archive_entry &item) { return item.name == manifest_name; });

    if (manifest == entries.end() || manifest->bytes.size() > manifest_limit) {
        return fail(error, engine::i18n::key::packageErrorFormat);
    }

    const std::string manifest_text(manifest->bytes.begin(),
                                    manifest->bytes.end());

    std::string recording;

    if (!parse_import_manifest(manifest_text, recording) ||
        !valid_recording_name(recording)) {
        return fail(error, engine::i18n::key::packageErrorFormat);
    }

    std::error_code code;
    fs::create_directories(native_path(root), code);

    if (code) {
        return fail(error, engine::i18n::key::packageErrorImport);
    }

    const std::string unique = unique_recording_name(root, recording);
    const std::string target = engine::platform::file::join(root, unique);

    fs::create_directories(native_path(target), code);

    if (code) {
        return fail(error, engine::i18n::key::packageErrorImport);
    }

    bool manifest_seen = false;

    const extract_status status =
        extract_entries(entries, target, manifest_seen);

    if (status != extract_status::Ok) {
        engine::platform::file::remove_tree(target);

        return fail(error, status == extract_status::Invalid
                               ? engine::i18n::key::packageErrorFormat
                               : engine::i18n::key::packageErrorImport);
    }

    if (!manifest_seen) {
        engine::platform::file::remove_tree(target);
        return fail(error, engine::i18n::key::packageErrorFormat);
    }

    imported_directory = target;
    return true;
}

} // namespace mano::game::recording
