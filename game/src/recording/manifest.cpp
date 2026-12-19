#include "manotete/game/recording/manifest.h"

#include <cstdint>
#include <exception>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

#include <nlohmann/json.hpp>

#include "manotete/engine/platform/file.h"
#include "manotete/game/recording/json_fields.h"
#include "manotete/game/recording/paths.h"
#include "manotete/game/recording/recording_io.h"

namespace manotete::game::recording {
namespace {
namespace fs = std::filesystem;
namespace fields = json_fields;

using json = nlohmann::ordered_json;
using recorder_detail::fail;
} // namespace

bool read_manifest(const std::string &directory, manifest &out,
                   std::string &error) {
    error.clear();

    const std::string path = engine::platform::file::join(
        {.directory = directory, .name = manifest_name});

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

    if (!fields::required_integer(root, "format_version", version) ||
        !format_version_supported(static_cast<int>(version))) {
        return fail(error, engine::i18n::key::packageErrorFormat);
    }

    manifest result;
    std::int64_t protocol_version = 0;
    std::int64_t start_ms = 0;
    std::int64_t end_ms = 0;
    std::int64_t duration_ms = 0;

    if (!fields::required_integer(root, "protocol_version", protocol_version) ||
        !fields::required_string(root, "name", result.name) ||
        !fields::required_string(root, "room_name", result.room_name) ||
        !fields::required_string(root, "map_id", result.map_id) ||
        !fields::required_string(root, "map_name", result.map_name) ||
        !fields::required_integer(root, "start_ms", start_ms) ||
        !fields::required_integer(root, "end_ms", end_ms) ||
        !fields::required_integer(root, "duration_ms", duration_ms) ||
        !fields::required_string(root, "thumbnail", result.thumbnail) ||
        !fields::required_boolean(root, "voice_synthesis",
                                  result.voice_synthesis) ||
        !fields::required_boolean(root, "recovered", result.recovered)) {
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

std::optional<int> manifest_format_version(const std::string &directory) {
    const std::string path = engine::platform::file::join(
        {.directory = directory, .name = manifest_name});

    if (!engine::platform::file::exists(path)) {
        return std::nullopt;
    }

    std::string text;

    try {
        text = engine::platform::file::read_text(path);
    } catch (const std::exception &) {
        return std::nullopt;
    }

    const json root = json::parse(text, nullptr, false);

    if (root.is_discarded() || !root.is_object()) {
        return std::nullopt;
    }

    std::int64_t version = 0;

    if (!fields::required_integer(root, "format_version", version)) {
        return std::nullopt;
    }

    return static_cast<int>(version);
}

bool write_manifest(const std::string &directory, const manifest &value,
                    std::string &error) {
    error.clear();

    json root;
    root.update({{"format_version", value.format_version}});
    root.update({{"protocol_version", value.protocol_version}});
    root.update({{"name", value.name}});
    root.update({{"room_name", value.room_name}});
    root.update({{"map_id", value.map_id}});
    root.update({{"map_name", value.map_name}});
    root.update({{"start_ms", value.start_ms}});
    root.update({{"end_ms", value.end_ms}});
    root.update({{"duration_ms", value.duration_ms}});
    root.update({{"thumbnail", value.thumbnail}});
    root.update({{"voice_synthesis", value.voice_synthesis}});
    root.update({{"recovered", value.recovered}});

    std::error_code code;

    fs::create_directories(engine::platform::file::native_path(directory),
                           code);

    if (code) {
        return fail(error, engine::i18n::key::packageErrorSave);
    }

    const std::string path = engine::platform::file::join(
        {.directory = directory, .name = manifest_name});

    try {
        engine::platform::file::write_atomic_text(path, root.dump(2));
    } catch (const std::exception &) {
        return fail(error, engine::i18n::key::packageErrorSave);
    }

    return true;
}
} // namespace manotete::game::recording
