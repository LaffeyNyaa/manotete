#include "manotete/game/recording/recorder_assets.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_map>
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
#include "manotete/game/play/room.h"
#include "manotete/game/recording/definition.h"
#include "manotete/game/recording/paths.h"

namespace manotete::game::recording::recorder_detail {
namespace {
namespace file = engine::platform::file;
namespace keys = engine::i18n::key;

std::string file_name_of(const std::string &path) {
    const std::size_t slash = path.find_last_of("/\\");
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

std::string parent_directory_of(const std::string &path) {
    const std::size_t slash = path.find_last_of("/\\");
    return slash == std::string::npos ? std::string() : path.substr(0, slash);
}

void warn_missing(const std::string &rel) {
    const std::string reason = localized(keys::scriptErrorAsset);

    engine::core::log_warning(keys::logFileCopyFailed, rel.c_str(),
                              reason.c_str());
}

struct asset_index {
    explicit asset_index(const net::session &session) {
        if (session.context().resources == nullptr) {
            return;
        }

        rel_by_path.reserve(session.context().resources->entries().size() +
                            session.context().owned.size());

        for (const net::resource_entry &entry :
             session.context().resources->entries()) {
            if (entry.available && !entry.rel.empty()) {
                rel_by_path.emplace(entry.path, entry.rel);
            }
        }

        for (const net::owned_resource &owned : session.context().owned) {
            if (!owned.rel.empty()) {
                rel_by_path.emplace(owned.path, owned.rel);
            }
        }
    }

    [[nodiscard]] const std::string *find(const std::string &path) const {
        const auto found = rel_by_path.find(path);
        return found == rel_by_path.end() ? nullptr : &found->second;
    }

    std::unordered_map<std::string, std::string> rel_by_path;
};

std::string stored_rel(const asset_index &index, const std::string &path) {
    if (path.empty()) {
        return {};
    }

    const std::string *rel = index.find(path);

    return rel != nullptr ? *rel : std::string{};
}

struct recorder_assets_io {
    static void warn_copy_failed(const std::string &rel) {
        const std::string detail = SDL_GetError();

        engine::core::log_warning(keys::logFileCopyFailed, rel.c_str(),
                                  detail.c_str());
    }

    static void add_copy(std::vector<asset_copy> &copies,
                         std::unordered_set<std::string> &stored,
                         const std::string &source, const std::string &rel) {
        if (source.empty() || rel.empty()) {
            return;
        }

        if (!stored.insert(rel).second) {
            return;
        }

        copies.push_back(asset_copy{.source = source, .rel = rel});
    }

    static std::string add_map_asset(const asset_index &index,
                                     const std::string &map_id,
                                     const std::string &source,
                                     std::vector<asset_copy> &copies,
                                     std::unordered_set<std::string> &stored) {
        if (source.empty()) {
            return {};
        }

        std::string rel = stored_rel(index, source);

        if (rel.empty()) {
            const std::string name = file_name_of(source);

            if (name.empty() || map_id.empty()) {
                return {};
            }

            rel = "maps/" + map_id + "/" + name;
        }

        add_copy(copies, stored, source, rel);
        return rel;
    }

    static void make_directories(const std::string &directory) {
        if (directory.empty()) {
            return;
        }

        std::error_code code;

        std::filesystem::create_directories(
            engine::platform::file::file_io::native_path(directory), code);
    }
};
} // namespace

net::message_room_state initial_room_state(const net::session &session) {
    net::message_room_state snapshot{};

    net::wire_copy(snapshot.room_name, session.room().room_name);
    net::wire_copy(snapshot.map_id, session.room().map_id);
    net::wire_copy(snapshot.map_name, session.room().map_name);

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

    definition.thumbnail = recorder_assets_io::add_map_asset(
        index, map_id, room_map.thumbnail, result.copies, stored);

    definition.scenes.reserve(room_map.scenes.size());

    for (const play::scene &source : room_map.scenes) {
        scene_definition scene;
        scene.name = source.name;

        scene.image = recorder_assets_io::add_map_asset(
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

        music.rel = recorder_assets_io::add_map_asset(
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
            recorder_assets_io::add_copy(result.copies, stored, source, rel);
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
            expression.rel = !source.rel.empty()
                                 ? source.rel
                                 : "characters/" + character.id + "/" +
                                       file_name_of(source.path);

            recorder_assets_io::add_copy(result.copies, stored, source.path,
                                         expression.rel);
        }

        definition.expressions.push_back(std::move(expression));
    }

    if (!character.voice.empty()) {
        const std::string rel = !character.voice_rel.empty()
                                    ? character.voice_rel
                                    : "characters/" + character.id + "/" +
                                          file_name_of(character.voice);

        recorder_assets_io::add_copy(result.copies, stored, character.voice,
                                     rel);
    }

    const std::string rel = "characters/" + character.id + "/character.json";
    const std::string source(session.resource_path(owner, rel));

    if (source.empty()) {
        warn_missing(rel);
    } else {
        recorder_assets_io::add_copy(result.copies, stored, source, rel);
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

    recorder_assets_io::make_directories(parent_directory_of(target));

    if (!file::file_io::copy_stream(
            {.source = copy.source, .destination = target})) {
        recorder_assets_io::warn_copy_failed(copy.rel);
    }
}
} // namespace manotete::game::recording::recorder_detail
