#include "mano/game/recording/manifest.h"

#include <cstdint>
#include <exception>
#include <filesystem>
#include <string>
#include <string_view>
#include <utility>

#include <nlohmann/json.hpp>

#include "mano/engine/i18n/locale.h"
#include "mano/engine/platform/file.h"

#include "mano/game/recording/paths.h"

namespace mano::game::recording {

namespace {

namespace fs = std::filesystem;

using json = nlohmann::ordered_json;

bool fail(std::string &error, std::string_view key) {
    error = std::string(engine::i18n::tr(key));
    return false;
}

bool read_string(const json &root, const char *key, std::string &out) {
    const auto value = root.find(key);

    if (value == root.end()) {
        return false;
    }

    if (!value->is_string()) {
        return false;
    }

    out = value->get<std::string>();
    return true;
}

bool read_integer(const json &root, const char *key, std::int64_t &out) {
    const auto value = root.find(key);

    if (value == root.end() || !value->is_number_integer()) {
        return false;
    }

    if (value->is_number_unsigned()) {
        out = static_cast<std::int64_t>(value->get<std::uint64_t>());
    } else {
        out = value->get<std::int64_t>();
    }

    return true;
}

bool read_boolean(const json &root, const char *key, bool &out) {
    const auto value = root.find(key);

    if (value == root.end() || !value->is_boolean()) {
        return false;
    }

    out = value->get<bool>();
    return true;
}

} // namespace

bool read_manifest(const std::string &directory, manifest &out,
                   std::string &error) {
    error.clear();

    const std::string path =
        engine::platform::file::join(directory, manifest_name);

    if (!engine::platform::file::exists(path)) {
        return fail(error, engine::i18n::key::packageErrorOpen);
    }

    std::string text;

    try {
        text = engine::platform::file::read_text(path);
    } catch (const std::exception &) {
        return fail(error, engine::i18n::key::packageErrorOpen);
    }

    const json root = json::parse(text, nullptr, false);

    if (root.is_discarded() || !root.is_object()) {
        return fail(error, engine::i18n::key::packageErrorFormat);
    }

    std::int64_t version = 0;

    if (!read_integer(root, "format_version", version) ||
        !format_version_supported(static_cast<int>(version))) {
        return fail(error, engine::i18n::key::packageErrorFormat);
    }

    manifest result;
    std::int64_t protocol_version = 0;
    std::int64_t start_ms = 0;
    std::int64_t end_ms = 0;
    std::int64_t duration_ms = 0;

    if (!read_integer(root, "protocol_version", protocol_version) ||
        !read_string(root, "name", result.name) ||
        !read_string(root, "room_name", result.room_name) ||
        !read_string(root, "map_id", result.map_id) ||
        !read_string(root, "map_name", result.map_name) ||
        !read_integer(root, "start_ms", start_ms) ||
        !read_integer(root, "end_ms", end_ms) ||
        !read_integer(root, "duration_ms", duration_ms) ||
        !read_string(root, "thumbnail", result.thumbnail) ||
        !read_boolean(root, "voice_synthesis", result.voice_synthesis) ||
        !read_boolean(root, "recovered", result.recovered)) {
        return fail(error, engine::i18n::key::packageErrorFormat);
    }

    if (duration_ms < 0) {
        return fail(error, engine::i18n::key::packageErrorFormat);
    }

    result.format_version = static_cast<int>(version);
    result.protocol_version = static_cast<int>(protocol_version);
    result.start_ms = start_ms;
    result.end_ms = end_ms;
    result.duration_ms = static_cast<std::uint64_t>(duration_ms);
    out = std::move(result);
    return true;
}

bool write_manifest(const std::string &directory, const manifest &value,
                    std::string &error) {
    error.clear();

    json root;
    root["format_version"] = value.format_version;
    root["protocol_version"] = value.protocol_version;
    root["name"] = value.name;
    root["room_name"] = value.room_name;
    root["map_id"] = value.map_id;
    root["map_name"] = value.map_name;
    root["start_ms"] = value.start_ms;
    root["end_ms"] = value.end_ms;
    root["duration_ms"] = value.duration_ms;
    root["thumbnail"] = value.thumbnail;
    root["voice_synthesis"] = value.voice_synthesis;
    root["recovered"] = value.recovered;

    std::error_code code;

    fs::create_directories(engine::platform::file::native_path(directory),
                           code);

    if (code) {
        return fail(error, engine::i18n::key::packageErrorSave);
    }

    const std::string path =
        engine::platform::file::join(directory, manifest_name);

    if (!engine::platform::file::write_text(path, root.dump(2))) {
        return fail(error, engine::i18n::key::packageErrorSave);
    }

    return true;
}

} // namespace mano::game::recording
