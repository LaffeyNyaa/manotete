#include "manotete/game/recording/recorder_assets.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_set>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/online/fishaudio.h"
#include "manotete/engine/platform/archive.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/assets/online_voice.h"
#include "manotete/game/net/resource_store.h"
#include "manotete/game/net/session.h"
#include "manotete/game/net/wire_writer.h"
#include "manotete/game/play/room.h"
#include "manotete/game/recording/asset_copy_builder.h"
#include "manotete/game/recording/asset_index.h"
#include "manotete/game/recording/definition.h"
#include "manotete/game/recording/paths.h"

namespace manotete::game::recording {
namespace {
namespace file = engine::platform::file;
namespace keys = engine::i18n::key;

std::string parent_directory_of(const std::string &path) {
    const std::size_t slash = path.find_last_of("/\\");
    return slash == std::string::npos ? std::string() : path.substr(0, slash);
}

void warn_missing(const std::string &rel) {
    const std::string reason = localized(keys::scriptErrorAsset);

    engine::core::log_warning(keys::logFileCopyFailed, rel.c_str(),
                              reason.c_str());
}
} // namespace

net::message_room_state initial_room_state(const net::session &session) {
    net::message_room_state snapshot{};

    net::wire_writer{snapshot.room_name}.copy(session.room().room_name);
    net::wire_writer{snapshot.map_id}.copy(session.room().map_id);
    net::wire_writer{snapshot.map_name}.copy(session.room().map_name);

    snapshot.capacity = session.room().capacity;
    snapshot.voice_synthesis = session.room().voice_synthesis ? 1 : 0;
    snapshot.voice_translation = session.room().voice_translation ? 1 : 0;

    snapshot.voice_online = session.room().voice_synthesis &&
                                    session.context().voice_backend.tts_online
                                ? 1
                                : 0;

    snapshot.mt_online = session.room().voice_translation &&
                                 session.context().voice_backend.mt_online
                             ? 1
                             : 0;

    const bool fish_online =
        session.room().voice_synthesis &&
        session.context().voice_backend.tts_online &&
        session.context().voice_backend.online.tts_provider ==
            engine::online::fishaudio_provider_id;

    const auto fish_flag = static_cast<std::uint8_t>(fish_online ? 1 : 0);

    // A joined client never receives the host's provider config, so only the
    // room snapshots tell it whether the room speaks through Fish.
    snapshot.voice_fish = session.context().room_state_seen
                              ? session.context().last_room_state.voice_fish
                              : fish_flag;

    const bool tone_online =
        session.room().voice_synthesis &&
        assets::tts_supports_tone({
            .provider = session.context().voice_backend.online.tts_provider,
            .model = session.context().voice_backend.online.tts_model,
        });

    const auto tone_flag = static_cast<std::uint8_t>(tone_online ? 1 : 0);

    // A joined client never receives the host's provider config, so only the
    // room snapshots tell it the backend's delivery capability.
    snapshot.voice_tone = session.context().room_state_seen
                              ? session.context().last_room_state.voice_tone
                              : tone_flag;

    for (const play::player &member : session.room().players) {
        if (snapshot.count >= net::max_players) {
            break;
        }

        snapshot.players.at(snapshot.count++) = member.info;
    }

    return snapshot;
}

map_assets build_map_assets(const net::session &session) {
    map_assets result;
    const play::map &room_map = session.room().map;

    const std::string map_id =
        room_map.id.empty() ? session.room().map_id : room_map.id;

    const asset_index index(session);
    std::unordered_set<std::string> stored;

    map_definition &definition = result.definition;

    definition.id = map_id;

    definition.name =
        room_map.name.empty() ? session.room().map_name : room_map.name;

    definition.spawn_scene = room_map.spawn_scene;

    definition.thumbnail = asset_copy_builder::add_map_asset(
        index, map_id, room_map.thumbnail, result.copies, stored);

    definition.scenes.reserve(room_map.scenes.size());

    for (const play::scene &source : room_map.scenes) {
        scene_definition scene;
        scene.name = source.name;

        scene.image = asset_copy_builder::add_map_asset(
            index, map_id, source.image, result.copies, stored);

        scene.position = source.position;
        scene.yaw = source.yaw;
        scene.indoor_echo = source.indoor_echo;
        scene.adjacent = source.adjacent;
        scene.music_id = source.music_id;
        definition.scenes.push_back(std::move(scene));
    }

    definition.musics.reserve(room_map.musics.size());

    for (const play::music &source : room_map.musics) {
        music_definition music;
        music.id = source.id;
        music.name = source.name;

        music.rel = asset_copy_builder::add_map_asset(
            index, map_id, source.path, result.copies, stored);

        music.gain = source.gain;
        music.global = source.global;
        definition.musics.push_back(std::move(music));
    }

    if (!map_id.empty()) {
        const std::string rel = "maps/" + map_id + "/map.json";
        const std::string source(session.resource_path(0, rel));

        if (source.empty()) {
            warn_missing(rel);
        } else {
            asset_copy_builder::add_copy(result.copies, stored, source, rel);
        }
    }

    return result;
}

character_assets build_character_assets(const net::session &session,
                                        const play::character &character,
                                        std::uint32_t owner) {
    character_assets result;
    std::unordered_set<std::string> stored;

    character_definition &definition = result.definition;

    definition.id = character.id;
    definition.name = character.name;
    definition.color = character.color;
    definition.expressions.reserve(character.expressions.size());

    for (const play::expression &source : character.expressions) {
        play::expression expression;
        expression.name = source.name;
        expression.non_humanoid = source.non_humanoid;

        if (!source.path.empty()) {
            expression.rel =
                !source.rel.empty()
                    ? source.rel
                    : "characters/" + character.id + "/" +
                          asset_copy_builder::file_name_of(source.path);

            asset_copy_builder::add_copy(result.copies, stored, source.path,
                                         expression.rel);
        }

        definition.expressions.push_back(std::move(expression));
    }

    if (!character.voice.empty()) {
        const std::string rel =
            !character.voice_rel.empty()
                ? character.voice_rel
                : "characters/" + character.id + "/" +
                      asset_copy_builder::file_name_of(character.voice);

        asset_copy_builder::add_copy(result.copies, stored, character.voice,
                                     rel);
    }

    const std::string rel = "characters/" + character.id + "/character.json";
    const std::string source(session.resource_path(owner, rel));

    if (source.empty()) {
        warn_missing(rel);
    } else {
        asset_copy_builder::add_copy(result.copies, stored, source, rel);
    }

    return result;
}

void copy_asset(const std::string &recording_directory,
                const asset_copy &copy) {
    if (copy.source.empty() || copy.rel.empty()) {
        return;
    }

    if (!engine::platform::archive::archive_io::safe_relative(copy.rel)) {
        warn_missing(copy.rel);
        return;
    }

    if (!file::file_io::exists(copy.source)) {
        warn_missing(copy.rel);
        return;
    }

    const std::string target =
        definition::asset_path(recording_directory, copy.rel);

    asset_copy_builder::make_directories(parent_directory_of(target));

    if (!file::file_io::copy_stream(
            {.source = copy.source, .destination = target})) {
        asset_copy_builder::warn_copy_failed(copy.rel);
    }
}
} // namespace manotete::game::recording
