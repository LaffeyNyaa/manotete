#include "manotete/game/recording/playback_derive.h"

#include <algorithm>
#include <cstdint>
#include <deque>
#include <exception>
#include <format>
#include <memory>
#include <mutex>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/recording/definition.h"
#include "manotete/game/recording/manifest.h"
#include "manotete/game/recording/paths.h"
#include "manotete/game/recording/replay_state.h"

namespace manotete::game::recording {
namespace {
void push_result(const std::shared_ptr<replay_derive_sink> &sink,
                 std::shared_ptr<replay_derive_result> result) {
    const std::scoped_lock lock(sink->mutex);
    sink->results.push_back(std::move(result));
}

bool format_version_mismatch(const std::string &directory) {
    const std::optional<int> version =
        manifest_io::manifest_format_version(directory);

    return version.has_value() && !format_version_supported(*version);
}

struct playback_derive_io {
    static bool read_manifest_for_load(const std::string &directory,
                                       manifest &loaded,
                                       replay_derive_result &result) {
        std::string error;

        const std::string manifest_file = engine::platform::file::join(
            {.directory = directory, .name = manifest_name});

        if (!manifest_io::read_manifest(directory, loaded, error)) {
            std::string_view key = engine::i18n::key::recordingErrorOpen;

            if (format_version_mismatch(directory)) {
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

    static bool
    read_source_for_load(const std::string &directory, const manifest &loaded,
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
};
} // namespace

void run_load_job(const std::shared_ptr<replay_derive_sink> &sink,
                  const std::string &directory,
                  std::uint64_t history_revision_seed) {
    auto result = std::make_shared<replay_derive_result>();
    result->initial = true;

    try {
        manifest loaded;
        std::shared_ptr<const replay_source> shared;

        if (playback_derive_io::read_manifest_for_load(directory, loaded,
                                                       *result) &&
            playback_derive_io::read_source_for_load(directory, loaded, *result,
                                                     shared)) {
            const bool voice_synthesis = loaded.voice_synthesis;

            const int camera =
                sink->camera != nullptr ? sink->camera->load() : -1;

            replay_cursor cursor;

            result->room = replay_state::derive_room(
                *shared, camera, voice_synthesis,
                {.time_ms = 0, .history_revision_seed = history_revision_seed},
                cursor);

            result->cursor = cursor;
            result->voices = voices_at(shared->events, 0);
            result->source = std::move(shared);
            result->meta = std::move(loaded);
            result->ok = true;
        }

        if (!result->ok) {
            engine::core::log_warning(engine::i18n::key::logRecordingLoadFailed,
                                      directory.c_str(),
                                      result->detail.c_str());
        }
    } catch (const std::exception &failure) {
        result->ok = false;

        result->error = std::string(
            engine::i18n::tr(engine::i18n::key::recordingErrorOpen));

        result->detail = failure.what();

        engine::core::log_warning(engine::i18n::key::logRecordingLoadFailed,
                                  directory.c_str(), result->detail.c_str());
    }

    push_result(sink, std::move(result));
}

void run_derive_job(const std::shared_ptr<replay_derive_sink> &sink,
                    const std::shared_ptr<const replay_source> &source,
                    const derive_request &request) {
    auto result = std::make_shared<replay_derive_result>();
    result->serial = request.serial;
    result->time_ms = request.position.time_ms;

    try {
        replay_cursor cursor;

        result->room = replay_state::derive_room(*source, request.camera_scene,
                                                 request.voice_synthesis,
                                                 request.position, cursor);

        result->cursor = cursor;
        result->voices = voices_at(source->events, request.position.time_ms);
        result->ok = true;
    } catch (const std::exception &failure) {
        result->ok = false;
        result->detail = failure.what();
    } catch (...) {
        result->ok = false;
    }

    push_result(sink, std::move(result));
}

bool has_music_events(const replay_source &source) {
    return std::ranges::any_of(source.events, [](const event &value) {
        return value.kind == event_kind::Music;
    });
}

std::string compose_room_label(const manifest &meta) {
    if (!meta.room_name.empty() && !meta.map_name.empty() &&
        meta.room_name != meta.map_name) {
        return meta.room_name + " - " + meta.map_name;
    }

    const std::string &named =
        meta.room_name.empty() ? meta.map_name : meta.room_name;

    return named.empty() ? meta.name : named;
}
} // namespace manotete::game::recording
