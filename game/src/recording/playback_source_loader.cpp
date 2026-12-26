#include "manotete/game/recording/playback_source_loader.h"

#include <format>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/recording/paths.h"
#include "manotete/game/recording/playback_derive.h"

namespace manotete::game::recording::detail {
bool playback_source_loader::version_mismatch(const std::string &directory) {
    const std::optional<int> version =
        manifest_io::manifest_format_version(directory);

    return version.has_value() && !format_version_supported(*version);
}

bool playback_source_loader::read_manifest(const std::string &directory,
                                           manifest &loaded,
                                           replay_derive_result &result) {
    std::string error;

    const std::string manifest_file = engine::platform::file::join(
        {.directory = directory, .name = manifest_name});

    if (!manifest_io::read_manifest(directory, loaded, error)) {
        std::string_view key = engine::i18n::key::recordingErrorOpen;

        if (version_mismatch(directory)) {
            key = engine::i18n::key::recordingErrorVersion;
        } else if (engine::platform::file::file_io::exists(manifest_file)) {
            key = engine::i18n::key::recordingErrorCorrupt;
        }

        result.error = std::string(engine::i18n::tr(key));
        result.detail = std::move(error);
        return false;
    }

    if (std::cmp_greater(loaded.protocol_version, net::protocol_version)) {
        result.error = std::string(
            engine::i18n::tr(engine::i18n::key::recordingErrorVersion));

        result.detail =
            std::format("format_version={} protocol_version={}",
                        loaded.format_version, loaded.protocol_version);

        return false;
    }

    return true;
}

bool playback_source_loader::read_source(
    const std::string &directory, const manifest &loaded,
    replay_derive_result &result,
    std::shared_ptr<const replay_source> &shared) {
    std::string error;
    replay_source source;

    if (!replay_state::load_replay_source(directory, source, error)) {
        result.error = std::string(
            engine::i18n::tr(engine::i18n::key::recordingErrorCorrupt));

        result.detail = std::move(error);
        return false;
    }

    if (source.map.scenes.empty()) {
        result.error = std::string(
            engine::i18n::tr(engine::i18n::key::recordingErrorCorrupt));

        result.detail = "map has no scene";
        return false;
    }

    if (loaded.duration_ms > 0) {
        source.duration_ms = loaded.duration_ms;
    }

    // Filled after allocation because a constructor run inside
    // `make_shared` counts as part of the allocation, which a type holding
    // strings and maps cannot promise not to throw.
    auto owned = std::make_shared<replay_source>();

    *owned = std::move(source);

    shared = owned;

    return true;
}
} // namespace manotete::game::recording::detail
