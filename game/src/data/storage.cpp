#include "mano/game/data/storage.h"

#include <algorithm>
#include <utility>

#include <SDL3/SDL.h>
#include <nlohmann/json.hpp>

#include "mano/engine/i18n/locale.h"
#include "mano/engine/platform/file.h"

#include "mano/game/data/entity_paths.h"

namespace mano::game::data {

namespace {

using json = nlohmann::ordered_json;

/** SDL_GlobDirectory returns filesystem order, which differs between NTFS and
    ext4; sorting keeps the loaded ids in one order on every filesystem. */
void sort_entries(char **entries, int count) {
    if (entries == nullptr) {
        return;
    }

    std::sort(entries, entries + count,
              [](const char *left, const char *right) {
                  return SDL_strcmp(left, right) < 0;
              });
}

character reset_character(const std::string &id) {
    character character_data;
    character_data.id = id;

    character_data.name =
        std::string(engine::i18n::tr(engine::i18n::key::characterNew));

    character_data.color = {140, 160, 255};
    character_data.gender = gender_kind::Other;
    character_data.speech_language = tts_language::Original;
    return character_data;
}

map reset_map(const std::string &id) {
    map map_data;
    map_data.id = id;
    map_data.name = std::string(engine::i18n::tr(engine::i18n::key::mapNew));
    map_data.spawn_scene = -1;
    return map_data;
}

/** The folder is the entity's id; a differing JSON id only marks paths that
    still carry the old prefix. */
bool parse_character(const std::string &directory, const std::string &dir_id,
                     character &out, bool &repaired) {
    const std::string json_path =
        engine::platform::file::join(directory, "character.json");

    if (!engine::platform::file::exists(json_path)) {
        return false;
    }

    std::string text;

    try {
        text = engine::platform::file::read_text(json_path);
    } catch (const std::exception &) {
        return false;
    }

    const json root = json::parse(text, nullptr, false);

    if (root.is_discarded()) {
        return false;
    }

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
                    static_cast<std::uint8_t>(SDL_clamp(component, 0, 255));
            }
        }
    }

    if (const auto it = root.find("gender");
        it != root.end() && it->is_number()) {
        character_data.gender = static_cast<gender_kind>(
            SDL_clamp(static_cast<double>(it->get<int>()), 0.0, 2.0));
    }

    if (const auto it = root.find("tts_language");
        it != root.end() && it->is_number()) {
        character_data.speech_language = static_cast<tts_language>(SDL_clamp(
            static_cast<double>(it->get<int>()), 0.0,
            static_cast<double>(static_cast<int>(tts_language::Count) - 1)));
    }

    if (const auto it = root.find("voice");
        it != root.end() && it->is_string()) {
        character_data.voice = it->get<std::string>();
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

    if (!stored_id.empty() && stored_id != dir_id) {
        rewrite_character_paths(character_data, stored_id, dir_id);
        repaired = true;
    }

    return true;
}

bool parse_map(const std::string &directory, const std::string &dir_id,
               map &out, bool &repaired) {
    const std::string json_path =
        engine::platform::file::join(directory, "map.json");

    if (!engine::platform::file::exists(json_path)) {
        return false;
    }

    std::string text;

    try {
        text = engine::platform::file::read_text(json_path);
    } catch (const std::exception &) {
        return false;
    }

    const json root = json::parse(text, nullptr, false);

    if (root.is_discarded()) {
        return false;
    }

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
                0.0f, 0.0f, 0.0f, 0.0f);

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
                        {static_cast<std::size_t>(scene_index), other_index});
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
                    SDL_clamp(gain->get<double>(), 0.0, 16.0));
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
        rewrite_map_paths(map_data, stored_id, dir_id);
        repaired = true;
    }

    return true;
}

} // namespace

void load_characters(store &data) {
    const std::string directory =
        engine::platform::file::join(data.user_dir(), "characters");

    int entry_count = 0;
    char **entries = SDL_GlobDirectory(directory.c_str(), "*", 0, &entry_count);
    sort_entries(entries, entry_count);

    for (int index = 0; entries != nullptr && index < entry_count; ++index) {
        const std::string entry_path =
            engine::platform::file::join(directory, entries[index]);

        SDL_PathInfo info;

        if (SDL_GetPathInfo(entry_path.c_str(), &info) &&
            info.type == SDL_PATHTYPE_DIRECTORY) {
            character parsed;
            bool repaired = false;

            if (parse_character(entry_path, entries[index], parsed, repaired)) {
                if (repaired) {
                    data.character_save(parsed);
                }

                data.characters().push_back(std::move(parsed));
            }
        }
    }

    SDL_free(entries);
}

void load_maps(store &data) {
    const std::string directory =
        engine::platform::file::join(data.user_dir(), "maps");

    int entry_count = 0;
    char **entries = SDL_GlobDirectory(directory.c_str(), "*", 0, &entry_count);
    sort_entries(entries, entry_count);

    for (int index = 0; entries != nullptr && index < entry_count; ++index) {
        const std::string entry_path =
            engine::platform::file::join(directory, entries[index]);

        SDL_PathInfo info;

        if (SDL_GetPathInfo(entry_path.c_str(), &info) &&
            info.type == SDL_PATHTYPE_DIRECTORY) {
            map parsed;
            bool repaired = false;

            if (parse_map(entry_path, entries[index], parsed, repaired)) {
                if (repaired) {
                    data.map_save(parsed);
                }

                data.maps().push_back(std::move(parsed));
            }
        }
    }

    SDL_free(entries);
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

    for (std::size_t index = 0; index < items.size(); ++index) {
        if (items[index].id == parsed.id) {
            items[index] = std::move(parsed);
            return index;
        }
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

    for (std::size_t index = 0; index < items.size(); ++index) {
        if (items[index].id == parsed.id) {
            items[index] = std::move(parsed);
            return index;
        }
    }

    items.push_back(std::move(parsed));
    return items.size() - 1;
}

} // namespace mano::game::data
