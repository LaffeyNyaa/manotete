#include "manotete/game/net/resource_manifest.h"

#include <format>

namespace manotete::game::net {
std::string character_json_rel(std::string_view id) {
    return std::format("characters/{}/character.json", id);
}

std::string map_json_rel(std::string_view id) {
    return std::format("maps/{}/map.json", id);
}

std::string script_json_rel(std::string_view id) {
    return std::format("scripts/{}/script.json", id);
}

std::vector<manifest_file>
character_manifest(const data::character &character_data) {
    std::vector<manifest_file> files;

    files.push_back({
        .kind = resource_kind::CharacterJson,
        .rel = character_json_rel(character_data.id),
    });

    for (const data::expression &expression_data : character_data.expressions) {
        if (!expression_data.sprite.empty()) {
            files.push_back({
                .kind = resource_kind::CharacterSprite,
                .rel = expression_data.sprite,
            });
        }
    }

    if (!character_data.voice.empty()) {
        files.push_back({
            .kind = resource_kind::CharacterVoice,
            .rel = character_data.voice,
        });
    }

    for (const data::preset &preset_data : character_data.presets) {
        if (!preset_data.voice.empty()) {
            files.push_back({
                .kind = resource_kind::CharacterPresetVoice,
                .rel = preset_data.voice,
            });
        }
    }

    return files;
}

std::vector<manifest_file> room_manifest(const data::map &map_data) {
    std::vector<manifest_file> files;

    files.push_back(
        {.kind = resource_kind::MapJson, .rel = map_json_rel(map_data.id)});

    if (!map_data.thumbnail.empty()) {
        files.push_back(
            {.kind = resource_kind::MapThumbnail, .rel = map_data.thumbnail});
    }

    for (const data::scene &scene_data : map_data.scenes) {
        if (!scene_data.image.empty()) {
            files.push_back(
                {.kind = resource_kind::MapScene, .rel = scene_data.image});
        }
    }

    for (const data::music_track &music : map_data.musics) {
        if (!music.rel.empty()) {
            files.push_back(
                {.kind = resource_kind::MapMusic, .rel = music.rel});
        }
    }

    return files;
}
} // namespace manotete::game::net
