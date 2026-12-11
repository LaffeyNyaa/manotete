#include <algorithm>
#include <cstring>
#include <format>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>

#include <SDL3/SDL.h>
#include <nlohmann/json.hpp>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/net/character_json.h"
#include "manotete/game/net/resource_store.h"
#include "manotete/game/net/session.h"

namespace manotete::game::net {
namespace {
using json = nlohmann::ordered_json;

bool map_load(session &session_data);

void preload_map(session &session_data) {
    if (session_data.game->assets == nullptr) {
        return;
    }

    if (!session_data.map.thumbnail.empty()) {
        session_data.game->assets->prefetch(session_data.map.thumbnail);
    }

    for (const session_scene &scene_data : session_data.map.scenes) {
        if (!scene_data.image.empty()) {
            session_data.game->assets->prefetch(scene_data.image);
        }
    }
}

bool character_load(session &session_data, session_player &player);

void preload_character(session &session_data, session_player &player) {
    if (session_data.game->assets == nullptr) {
        return;
    }

    for (const session_expression &expression_data :
         player.character.expressions) {
        if (!expression_data.path.empty()) {
            session_data.game->assets->texture(expression_data.path);
        }
    }
}
} // namespace

owned_resource *owned_add(session &session_data,
                          const std::uint8_t hash[hash_size], const char *rel,
                          const char *path, resource_kind kind,
                          std::uint32_t owner) {
    for (owned_resource &owned : session_data.owned) {
        if (owned.rel != rel) {
            continue;
        }

        /** A file offered again after its contents changed has to be served
            under its new digest, or the upload request that arrives for the
            new hash finds nothing here and the room waits forever. */
        if (!hash_equals(owned.hash.data(), hash)) {
            std::memcpy(owned.hash.data(), hash, hash_size);
            owned.path = path;
        }

        owned.kind = static_cast<std::uint8_t>(kind);
        owned.owner = owner;

        return &owned;
    }

    owned_resource owned;
    std::memcpy(owned.hash.data(), hash, hash_size);
    owned.rel = rel;
    owned.path = path;
    owned.kind = static_cast<std::uint8_t>(kind);
    owned.owner = owner;
    session_data.owned.push_back(std::move(owned));
    return &session_data.owned.back();
}

const owned_resource *owned_find_hash(const session &session_data,
                                      const std::uint8_t hash[hash_size]) {
    const auto found = std::ranges::find_if(
        session_data.owned, [hash](const owned_resource &owned) {
            return hash_equals(owned.hash.data(), hash);
        });

    return found != session_data.owned.end() ? &*found : nullptr;
}

const owned_resource *owned_find_rel(const session &session_data,
                                     const std::string &rel) {
    const auto found = std::ranges::find_if(
        session_data.owned,
        [&rel](const owned_resource &owned) { return owned.rel == rel; });

    return found != session_data.owned.end() ? &*found : nullptr;
}

void release_character(session &session_data, session_player &player) {
    if (!player.character.loaded) {
        return;
    }

    if (session_data.game->assets != nullptr) {
        for (const session_expression &expression_data :
             player.character.expressions) {
            if (!expression_data.path.empty()) {
                session_data.game->assets->drop(expression_data.path);
            }
        }
    }

    player.character = session_character{};
}

void map_clear(session_map &map_data) { map_data = session_map{}; }

namespace {
bool map_load(session &session_data) {
    if (session_data.map_loaded) {
        return true;
    }

    const std::string rel =
        std::format("maps/{}/map.json", session_data.map_id);

    const resource_entry *entry = session_data.resources->find_rel(0, rel);

    if (entry == nullptr || !entry->available) {
        return false;
    }

    std::string text;

    try {
        text = engine::platform::file::read_text(entry->path);
    } catch (const std::exception &) {
        return false;
    }

    const json root = json::parse(text, nullptr, false);

    if (root.is_discarded()) {
        return false;
    }

    map_clear(session_data.map);
    session_data.map.id = session_data.map_id;
    session_data.map.name = session_data.map_name;
    session_data.map.spawn_scene = -1;

    if (const auto it = root.find("name");
        it != root.end() && it->is_string()) {
        session_data.map.name = it->get<std::string>();
    }

    if (const auto it = root.find("spawn_scene");
        it != root.end() && it->is_number()) {
        session_data.map.spawn_scene = it->get<int>();
    }

    if (const auto it = root.find("thumbnail");
        it != root.end() && it->is_string()) {
        session_data.map.thumbnail =
            resource_path(session_data, 0, it->get<std::string>());
    }

    if (session_data.map.thumbnail.empty()) {
        session_data.map.thumbnail = session_data.thumbnail_path;
    }

    const auto scenes = root.find("scenes");
    const bool scenes_valid = scenes != root.end() && scenes->is_array();

    if (scenes_valid) {
        session_data.map.scenes.reserve(scenes->size());

        for (const json &item : *scenes) {
            if (!item.is_object()) {
                continue;
            }

            session_scene target;

            if (const auto scene_name = item.find("name");
                scene_name != item.end() && scene_name->is_string()) {
                target.name = scene_name->get<std::string>();
            }

            if (const auto image = item.find("image");
                image != item.end() && image->is_string()) {
                target.image =
                    resource_path(session_data, 0, image->get<std::string>());
            }

            if (const auto position = item.find("position");
                position != item.end() && position->is_array() &&
                position->size() == 3) {
                for (std::size_t axis = 0; axis < 3; ++axis) {
                    const json &value = (*position)[axis];

                    if (value.is_number()) {
                        target.position[axis] =
                            static_cast<float>(value.get<double>());
                    }
                }
            }

            if (const auto yaw = item.find("yaw");
                yaw != item.end() && yaw->is_number()) {
                target.yaw = static_cast<float>(yaw->get<double>());
            }

            if (const auto indoor_echo = item.find("indoor_echo");
                indoor_echo != item.end() && indoor_echo->is_boolean()) {
                target.indoor_echo = indoor_echo->get<bool>();
            }

            if (const auto adjacent = item.find("adjacent");
                adjacent != item.end() && adjacent->is_array()) {
                for (const json &value : *adjacent) {
                    if (value.is_number()) {
                        target.adjacent.push_back(value.get<int>());
                    }
                }
            }

            if (const auto music_id = item.find("music_id");
                music_id != item.end() && music_id->is_string()) {
                target.music_id = music_id->get<std::string>();
            }

            session_data.map.scenes.push_back(std::move(target));
        }
    }

    if (const auto musics = root.find("musics");
        musics != root.end() && musics->is_array()) {
        session_data.map.musics.reserve(musics->size());

        for (const json &item : *musics) {
            if (!item.is_object()) {
                continue;
            }

            const auto id = item.find("id");
            const auto rel_field = item.find("rel");

            if (id == item.end() || !id->is_string() ||
                id->get<std::string>().empty() || rel_field == item.end() ||
                !rel_field->is_string() ||
                rel_field->get<std::string>().empty()) {
                continue;
            }

            session_music music;
            music.id = id->get<std::string>();

            music.path =
                resource_path(session_data, 0, rel_field->get<std::string>());

            if (const auto name = item.find("name");
                name != item.end() && name->is_string()) {
                music.name = name->get<std::string>();
            }

            if (const auto gain = item.find("gain");
                gain != item.end() && gain->is_number()) {
                music.gain = static_cast<float>(
                    SDL_clamp(gain->get<double>(), 0.0, 16.0));
            }

            if (const auto global = item.find("global");
                global != item.end() && global->is_boolean()) {
                music.global = global->get<bool>();
            }

            session_data.map.musics.push_back(std::move(music));
        }
    }

    session_data.map_loaded = !session_data.map.scenes.empty();

    return session_data.map_loaded;
}

bool character_load(session &session_data, session_player &player) {
    if (wire_text(player.info.character_id, id_capacity).empty()) {
        return false;
    }

    if (player.character.loaded &&
        player.character.id ==
            wire_text(player.info.character_id, id_capacity)) {
        return true;
    }

    const std::string rel =
        std::format("characters/{}/character.json",
                    wire_text(player.info.character_id, id_capacity));

    const resource_entry *entry =
        session_data.resources->find_rel(player.info.resource_owner, rel);

    if (entry == nullptr || !entry->available) {
        return false;
    }

    std::string text;

    try {
        text = engine::platform::file::read_text(entry->path);
    } catch (const std::exception &) {
        return false;
    }

    const std::optional<character_json> parsed = parse_character_json(text);

    if (!parsed) {
        return false;
    }

    release_character(session_data, player);
    session_character &character_data = player.character;
    character_data.id = wire_text(player.info.character_id, id_capacity);
    character_data.name = wire_text(player.info.character_name, name_capacity);
    std::memcpy(character_data.color.data(), player.info.color, 3);
    character_data.gender = data::gender_kind::Other;
    character_data.loaded = true;

    if (parsed->name) {
        character_data.name = *parsed->name;
    }

    if (parsed->color) {
        for (std::size_t channel = 0; channel < 3; ++channel) {
            if (parsed->color->present[channel]) {
                character_data.color[channel] = parsed->color->value[channel];
            }
        }
    }

    if (parsed->gender) {
        character_data.gender = *parsed->gender;
    }

    if (parsed->humanoid) {
        character_data.humanoid = *parsed->humanoid;
    }

    if (parsed->speech_language) {
        character_data.speech_language = *parsed->speech_language;
    }

    if (parsed->fish_audio_voice) {
        character_data.fish_audio_voice = *parsed->fish_audio_voice;
    }

    if (parsed->voice && !parsed->voice->empty()) {
        character_data.voice_rel = *parsed->voice;

        character_data.voice = resource_path(
            session_data, player.info.resource_owner, character_data.voice_rel);
    }

    for (const character_preset_json &source : parsed->presets) {
        if (character_data.presets.size() >= data::max_presets) {
            break;
        }

        play::preset target;
        target.text = source.text;

        if (source.name) {
            target.name = *source.name;
        }

        if (source.voice) {
            target.voice_rel = *source.voice;

            target.voice = resource_path(
                session_data, player.info.resource_owner, target.voice_rel);
        }

        character_data.presets.push_back(std::move(target));
    }

    character_data.expressions.reserve(parsed->expressions.size());

    std::ranges::transform(
        parsed->expressions, std::back_inserter(character_data.expressions),
        [&session_data, &player](const character_expression_json &source) {
            session_expression target;

            target.name = source.name;
            target.rel = source.sprite;

            target.path = resource_path(session_data,
                                        player.info.resource_owner, target.rel);

            return target;
        });

    character_data.terms = parsed->terms;

    return true;
}

void resolve_character(session &session_data, session_player &player) {
    bool ready = false;

    for (session_expression &expression_data : player.character.expressions) {
        if (expression_data.path.empty() && !expression_data.rel.empty()) {
            expression_data.path = resource_path(
                session_data, player.info.resource_owner, expression_data.rel);

            if (!expression_data.path.empty()) {
                ready = true;
            }
        }
    }

    if (player.character.voice.empty() && !player.character.voice_rel.empty()) {
        player.character.voice =
            resource_path(session_data, player.info.resource_owner,
                          player.character.voice_rel);
    }

    for (play::preset &preset : player.character.presets) {
        if (preset.voice.empty() && !preset.voice_rel.empty()) {
            preset.voice = resource_path(
                session_data, player.info.resource_owner, preset.voice_rel);
        }
    }

    if (ready) {
        preload_character(session_data, player);
    }
}
} // namespace

std::optional<character_json> parse_character_json(std::string_view text) {
    const json root = json::parse(text.begin(), text.end(), nullptr, false);

    if (root.is_discarded() || !root.is_object()) {
        return std::nullopt;
    }

    character_json parsed;

    if (const auto name = root.find("name");
        name != root.end() && name->is_string()) {
        parsed.name = name->get<std::string>();
    }

    if (const auto color = root.find("color");
        color != root.end() && color->is_array() && color->size() == 3) {
        character_color_json parsed_color;

        for (std::size_t channel = 0; channel < 3; ++channel) {
            const json &value = (*color)[channel];

            if (value.is_number()) {
                parsed_color.value[channel] = static_cast<std::uint8_t>(
                    SDL_clamp(static_cast<int>(value.get<double>()), 0, 255));

                parsed_color.present[channel] = true;
            }
        }

        parsed.color = parsed_color;
    }

    if (const auto gender = root.find("gender");
        gender != root.end() && gender->is_number()) {
        parsed.gender =
            static_cast<data::gender_kind>(SDL_clamp(gender->get<int>(), 0, 2));
    }

    if (const auto humanoid = root.find("humanoid");
        humanoid != root.end() && humanoid->is_boolean()) {
        parsed.humanoid = humanoid->get<bool>();
    }

    if (const auto language = root.find("tts_language");
        language != root.end() && language->is_number()) {
        parsed.speech_language = static_cast<data::tts_language>(
            SDL_clamp(language->get<int>(), 0,
                      static_cast<int>(data::tts_language::Count) - 1));
    }

    if (const auto fish = root.find("fish_audio_voice");
        fish != root.end() && fish->is_string()) {
        parsed.fish_audio_voice = fish->get<std::string>();
    }

    if (const auto voice = root.find("voice");
        voice != root.end() && voice->is_string()) {
        parsed.voice = voice->get<std::string>();
    }

    if (const auto persona = root.find("persona");
        persona != root.end() && persona->is_string()) {
        parsed.persona = persona->get<std::string>();
    }

    if (const auto expressions = root.find("expressions");
        expressions != root.end() && expressions->is_array()) {
        for (const json &item : *expressions) {
            if (!item.is_object()) {
                continue;
            }

            const auto name = item.find("name");
            const auto sprite = item.find("sprite");

            if (name == item.end() || !name->is_string() ||
                sprite == item.end() || !sprite->is_string()) {
                continue;
            }

            parsed.expressions.push_back(
                {name->get<std::string>(), sprite->get<std::string>()});
        }
    }

    if (const auto presets = root.find("presets");
        presets != root.end() && presets->is_array()) {
        for (const json &item : *presets) {
            if (!item.is_object()) {
                continue;
            }

            const auto speech = item.find("text");

            if (speech == item.end() || !speech->is_string()) {
                continue;
            }

            character_preset_json preset;
            preset.text = speech->get<std::string>();

            if (const auto name = item.find("name");
                name != item.end() && name->is_string()) {
                preset.name = name->get<std::string>();
            }

            if (const auto voice = item.find("voice");
                voice != item.end() && voice->is_string() &&
                !voice->get<std::string>().empty()) {
                preset.voice = voice->get<std::string>();
            }

            parsed.presets.push_back(std::move(preset));
        }
    }

    if (const auto terms = root.find("terms");
        terms != root.end() && terms->is_array()) {
        for (const json &item : *terms) {
            if (!item.is_object()) {
                continue;
            }

            const auto source = item.find("source");
            const auto target = item.find("target");

            if (source == item.end() || !source->is_string() ||
                target == item.end() || !target->is_string()) {
                continue;
            }

            data::term term_data;
            term_data.source = source->get<std::string>();
            term_data.target = target->get<std::string>();
            parsed.terms.push_back(std::move(term_data));
        }
    }

    return parsed;
}

void refresh_runtime(session &session_data) {
    if (!session_data.map_loaded && map_load(session_data)) {
        preload_map(session_data);
    }

    for (session_player &player : session_data.players) {
        if (player.character.loaded &&
            player.character.id ==
                wire_text(player.info.character_id, id_capacity)) {
            resolve_character(session_data, player);
            continue;
        }

        if (character_load(session_data, player)) {
            preload_character(session_data, player);
        }
    }
}

void run_load_task(session &session_data) {
    if (session_data.load_task == 0) {
        map_load(session_data);
        preload_map(session_data);
    } else {
        const std::size_t index =
            static_cast<std::size_t>(session_data.load_task) - 1;

        if (index < session_data.players.size()) {
            session_player &player = session_data.players[index];

            const std::string id{
                wire_text(player.info.character_id, id_capacity)};

            if (character_load(session_data, player)) {
                preload_character(session_data, player);
            } else if (!id.empty()) {
                engine::core::log_error(engine::i18n::key::logCharacterMissing,
                                        id.c_str());
            }
        }
    }

    ++session_data.load_task;
}
} // namespace manotete::game::net
