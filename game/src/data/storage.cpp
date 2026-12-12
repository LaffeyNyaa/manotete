#include "manotete/game/data/storage.h"

#include <algorithm>
#include <exception>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/data/entity_paths.h"
#include "manotete/game/data/storage_json.h"

namespace manotete::game::data {
namespace storage_detail {
std::optional<nlohmann::ordered_json>
read_document(const std::string &directory, const char *file_name) {
    const std::string path = engine::platform::file::join(directory, file_name);

    if (!engine::platform::file::exists(path)) {
        return std::nullopt;
    }

    try {
        nlohmann::ordered_json root = nlohmann::ordered_json::parse(
            engine::platform::file::read_text(path), nullptr, false);

        if (!root.is_discarded()) {
            return root;
        }
    } catch (const std::exception &error) {
        // An unreadable document reads as absent, so its reason must reach the
        // log or a damaged entity file is invisible.
        engine::core::log_warning(engine::i18n::key::logUnexpectedError,
                                  error.what());
    }

    return std::nullopt;
}
} // namespace storage_detail

namespace {
using json = nlohmann::ordered_json;

character reset_character(std::string_view id) {
    character character_data;
    character_data.id = std::string(id);

    character_data.name =
        std::string(engine::i18n::tr(engine::i18n::key::characterNew));

    character_data.color = {140, 160, 255};
    character_data.gender = gender_kind::Other;
    character_data.speech_language = tts_language::Original;
    return character_data;
}

map reset_map(std::string_view id) {
    map map_data;
    map_data.id = std::string(id);
    map_data.name = std::string(engine::i18n::tr(engine::i18n::key::mapNew));
    map_data.spawn_scene = -1;
    return map_data;
}

/** The folder is the entity's id; a differing JSON id only marks paths that
    still carry the old prefix. */
bool parse_character(const std::string &directory, std::string_view dir_id,
                     character &out, bool &repaired) {
    const std::optional<json> document =
        storage_detail::read_document(directory, "character.json");

    if (!document) {
        return false;
    }

    const json &root = *document;

    out = reset_character(dir_id);
    repaired = false;
    character &character_data = out;

    std::string stored_id;

    if (const auto it = root.find("id"); it != root.end() && it->is_string()) {
        stored_id = it->get<std::string>();
    }

    if (const auto it = root.find("name");
        it != root.end() && it->is_string()) {
        character_data.name = it->get<std::string>();
    }

    if (const auto it = root.find("color");
        it != root.end() && it->is_array() && it->size() == 3) {
        for (std::size_t channel = 0; channel < 3; ++channel) {
            const json &value = (*it)[channel];

            if (value.is_number()) {
                const int component = static_cast<int>(value.get<double>());

                character_data.color[channel] =
                    static_cast<std::uint8_t>(std::clamp(component, 0, 255));
            }
        }
    }

    if (const auto it = root.find("gender");
        it != root.end() && it->is_number()) {
        character_data.gender =
            static_cast<gender_kind>(std::clamp(it->get<int>(), 0, 2));
    }

    if (const auto it = root.find("humanoid");
        it != root.end() && it->is_boolean()) {
        character_data.humanoid = it->get<bool>();
    }

    if (const auto it = root.find("tts_language");
        it != root.end() && it->is_number()) {
        character_data.speech_language = static_cast<tts_language>(std::clamp(
            it->get<int>(), 0, static_cast<int>(tts_language::Count) - 1));
    }

    if (const auto it = root.find("voice");
        it != root.end() && it->is_string()) {
        character_data.voice = it->get<std::string>();
    }

    if (const auto it = root.find("fish_audio_voice");
        it != root.end() && it->is_string()) {
        character_data.fish_audio_voice = it->get<std::string>();
    }

    if (const auto it = root.find("persona");
        it != root.end() && it->is_string()) {
        character_data.persona = it->get<std::string>();
    }

    if (const auto it = root.find("expressions");
        it != root.end() && it->is_array()) {
        for (const json &item : *it) {
            if (!item.is_object()) {
                continue;
            }

            const auto expression_name = item.find("name");
            const auto sprite = item.find("sprite");

            if (expression_name == item.end() ||
                !expression_name->is_string() || sprite == item.end() ||
                !sprite->is_string()) {
                continue;
            }

            character_data.expression_add(expression_name->get<std::string>(),
                                          sprite->get<std::string>());
        }
    }

    if (const auto it = root.find("terms");
        it != root.end() && it->is_array()) {
        for (const json &item : *it) {
            if (!item.is_object()) {
                continue;
            }

            const auto source = item.find("source");
            const auto target = item.find("target");

            if (source == item.end() || !source->is_string() ||
                target == item.end() || !target->is_string()) {
                continue;
            }

            term *term_data = character_data.term_add();

            if (term_data == nullptr) {
                break;
            }

            term_data->source = source->get<std::string>();
            term_data->target = target->get<std::string>();
        }
    }

    if (const auto it = root.find("presets");
        it != root.end() && it->is_array()) {
        for (const json &item : *it) {
            if (!item.is_object()) {
                continue;
            }

            const auto preset_name = item.find("name");
            const auto text = item.find("text");

            if (preset_name == item.end() || !preset_name->is_string() ||
                text == item.end() || !text->is_string()) {
                continue;
            }

            const std::string name = name_trim(preset_name->get<std::string>());
            const std::string speech = text->get<std::string>();

            if (name.empty() || name.size() > preset_name_capacity ||
                name_trim(speech).empty() ||
                speech.size() > preset_text_capacity) {
                continue;
            }

            preset *preset_data = character_data.preset_add();

            if (preset_data == nullptr) {
                break;
            }

            preset_data->name = name;
            preset_data->text = speech;

            if (const auto voice = item.find("voice");
                voice != item.end() && voice->is_string()) {
                preset_data->voice = voice->get<std::string>();
            }
        }
    }

    if (!stored_id.empty() && stored_id != dir_id) {
        rewrite_character_paths(character_data,
                                {stored_id, std::string(dir_id)});

        repaired = true;
    }

    return true;
}

bool parse_map(const std::string &directory, std::string_view dir_id, map &out,
               bool &repaired) {
    const std::optional<json> document =
        storage_detail::read_document(directory, "map.json");

    if (!document) {
        return false;
    }

    const json &root = *document;

    out = reset_map(dir_id);
    repaired = false;
    map &map_data = out;

    std::string stored_id;

    if (const auto it = root.find("id"); it != root.end() && it->is_string()) {
        stored_id = it->get<std::string>();
    }

    if (const auto it = root.find("name");
        it != root.end() && it->is_string()) {
        map_data.name = it->get<std::string>();
    }

    if (const auto it = root.find("thumbnail");
        it != root.end() && it->is_string()) {
        map_data.thumbnail = it->get<std::string>();
    }

    if (const auto it = root.find("background");
        it != root.end() && it->is_string()) {
        map_data.background = it->get<std::string>();
    }

    if (const auto it = root.find("spawn_scene");
        it != root.end() && it->is_number()) {
        map_data.spawn_scene = it->get<int>();
    }

    struct adjacency_edge {
        std::size_t scene_index;
        int other_index;
    };
    std::vector<adjacency_edge> edges;

    if (const auto it = root.find("scenes");
        it != root.end() && it->is_array()) {
        for (const json &item : *it) {
            if (!item.is_object()) {
                continue;
            }

            const auto scene_name = item.find("name");
            const auto image = item.find("image");
            const auto position = item.find("position");
            const auto yaw = item.find("yaw");
            const auto adjacent = item.find("adjacent");

            const int scene_index = map_data.scene_add(
                scene_name != item.end() && scene_name->is_string()
                    ? scene_name->get<std::string>()
                    : std::string(
                          engine::i18n::tr(engine::i18n::key::labelScene)),
                {.position = {0.0f, 0.0f, 0.0f}, .yaw = 0.0f});

            if (scene_index < 0) {
                continue;
            }

            scene &scene_data =
                map_data.scenes[static_cast<std::size_t>(scene_index)];

            if (image != item.end() && image->is_string()) {
                scene_data.image = image->get<std::string>();
            }

            if (position != item.end() && position->is_array() &&
                position->size() == 3) {
                for (std::size_t axis = 0; axis < 3; ++axis) {
                    const json &value = (*position)[axis];

                    scene_data.position[axis] =
                        value.is_number()
                            ? static_cast<float>(value.get<double>())
                            : 0.0f;
                }
            }

            if (yaw != item.end() && yaw->is_number()) {
                scene_data.yaw = static_cast<float>(yaw->get<double>());
            }

            if (const auto indoor_echo = item.find("indoor_echo");
                indoor_echo != item.end() && indoor_echo->is_boolean()) {
                scene_data.indoor_echo = indoor_echo->get<bool>();
            }

            if (adjacent != item.end() && adjacent->is_array()) {
                for (const json &value : *adjacent) {
                    if (!value.is_number()) {
                        continue;
                    }

                    const int other_index = value.get<int>();

                    if (other_index < 0 || other_index == scene_index) {
                        continue;
                    }

                    edges.push_back(
                        {.scene_index = static_cast<std::size_t>(scene_index),
                         .other_index = other_index});
                }
            }

            if (const auto music_id = item.find("music_id");
                music_id != item.end() && music_id->is_string()) {
                scene_data.music_id = music_id->get<std::string>();
            }
        }
    }

    for (const adjacency_edge &edge : edges) {
        map_data.scene_add_adjacent(edge.scene_index,
                                    static_cast<std::size_t>(edge.other_index));
    }

    if (const auto musics = root.find("musics");
        musics != root.end() && musics->is_array()) {
        map_data.musics.reserve(musics->size());

        for (const json &item : *musics) {
            if (!item.is_object()) {
                continue;
            }

            const auto id = item.find("id");
            const auto rel = item.find("rel");

            if (id == item.end() || !id->is_string() ||
                id->get<std::string>().empty() || rel == item.end() ||
                !rel->is_string() || rel->get<std::string>().empty()) {
                continue;
            }

            music_track music;
            music.id = id->get<std::string>();
            music.rel = rel->get<std::string>();

            if (const auto name = item.find("name");
                name != item.end() && name->is_string()) {
                music.name = name->get<std::string>();
            }

            if (const auto gain = item.find("gain");
                gain != item.end() && gain->is_number()) {
                music.gain = static_cast<float>(
                    std::clamp(gain->get<double>(), 0.0, 16.0));
            }

            if (const auto global = item.find("global");
                global != item.end() && global->is_boolean()) {
                music.global = global->get<bool>();
            }

            map_data.musics.push_back(std::move(music));
        }
    }

    if (map_data.spawn_scene < 0 && !map_data.scenes.empty()) {
        map_data.spawn_scene = 0;
    }

    if (map_data.spawn_scene >= 0 &&
        static_cast<std::size_t>(map_data.spawn_scene) >=
            map_data.scenes.size()) {
        map_data.spawn_scene =
            !map_data.scenes.empty()
                ? static_cast<int>(map_data.scenes.size()) - 1
                : -1;
    }

    if (!stored_id.empty() && stored_id != dir_id) {
        rewrite_map_paths(map_data, {stored_id, std::string(dir_id)});
        repaired = true;
    }

    return true;
}
} // namespace

void load_characters(store &data) {
    const std::string directory =
        engine::platform::file::join(data.user_dir(), "characters");

    for (const std::string &entry : engine::platform::file::entries(
             directory, "*",
             engine::platform::file::entry_filter::Directories)) {
        const std::string entry_path =
            engine::platform::file::join(directory, entry);

        character parsed;
        bool repaired = false;

        if (parse_character(entry_path, entry, parsed, repaired)) {
            if (repaired) {
                data.character_save(parsed);
            }

            data.characters().push_back(std::move(parsed));
        }
    }
}

void load_maps(store &data) {
    const std::string directory =
        engine::platform::file::join(data.user_dir(), "maps");

    for (const std::string &entry : engine::platform::file::entries(
             directory, "*",
             engine::platform::file::entry_filter::Directories)) {
        const std::string entry_path =
            engine::platform::file::join(directory, entry);

        map parsed;
        bool repaired = false;

        if (parse_map(entry_path, entry, parsed, repaired)) {
            if (repaired) {
                data.map_save(parsed);
            }

            data.maps().push_back(std::move(parsed));
        }
    }
}

std::size_t store::character_reload(const std::string &id) {
    character parsed;
    bool repaired = false;

    if (!parse_character(path("characters/" + id), id, parsed, repaired)) {
        return SIZE_MAX;
    }

    if (repaired) {
        character_save(parsed);
    }

    std::vector<character> &items = characters();

    const auto found = std::ranges::find(items, parsed.id, &character::id);

    if (found != items.end()) {
        *found = std::move(parsed);
        return static_cast<std::size_t>(found - items.begin());
    }

    items.push_back(std::move(parsed));
    return items.size() - 1;
}

std::size_t store::map_reload(const std::string &id) {
    map parsed;
    bool repaired = false;

    if (!parse_map(path("maps/" + id), id, parsed, repaired)) {
        return SIZE_MAX;
    }

    if (repaired) {
        map_save(parsed);
    }

    std::vector<map> &items = maps();

    const auto found = std::ranges::find(items, parsed.id, &map::id);

    if (found != items.end()) {
        *found = std::move(parsed);
        return static_cast<std::size_t>(found - items.begin());
    }

    items.push_back(std::move(parsed));
    return items.size() - 1;
}
} // namespace manotete::game::data
