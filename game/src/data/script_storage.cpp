#include "mano/game/data/storage.h"

#include <algorithm>

#include <SDL3/SDL.h>
#include <nlohmann/json.hpp>

#include "mano/engine/i18n/locale.h"
#include "mano/engine/platform/file.h"

#include "mano/game/data/entity_paths.h"
#include "mano/game/data/model.h"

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

script_document reset_script(const std::string &id) {
    script_document script_data;
    script_data.id = id;

    script_data.name =
        std::string(engine::i18n::tr(engine::i18n::key::scriptNew));

    return script_data;
}

bool parse_script(store &data, const std::string &directory,
                  const std::string &dir_id) {
    const std::string json_path =
        engine::platform::file::join(directory, "script.json");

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

    script_document &script_data = data.scripts().emplace_back();
    script_data = reset_script(dir_id);

    std::string stored_id;

    if (const auto it = root.find("id"); it != root.end() && it->is_string()) {
        stored_id = it->get<std::string>();
    }

    if (const auto it = root.find("name");
        it != root.end() && it->is_string()) {
        script_data.name = it->get<std::string>();
    }

    if (const auto it = root.find("map_id");
        it != root.end() && it->is_string()) {
        script_data.map_id = it->get<std::string>();
    }

    if (const auto scenes = root.find("scenes");
        scenes != root.end() && scenes->is_array()) {
        for (const json &scene_item : *scenes) {
            if (!scene_item.is_object()) {
                continue;
            }

            std::string scene_name(
                engine::i18n::tr(engine::i18n::key::labelScene));

            if (const auto name = scene_item.find("name");
                name != scene_item.end() && name->is_string()) {
                scene_name = name->get<std::string>();
            }

            int map_scene = -1;

            if (const auto index = scene_item.find("map_scene");
                index != scene_item.end() && index->is_number()) {
                map_scene = index->get<int>();

                if (map_scene < -1) {
                    map_scene = -1;
                }
            }

            const int scene_index =
                script_data.scene_add(std::move(scene_name), map_scene);

            script_scene_entry &entry =
                script_data.scenes[static_cast<std::size_t>(scene_index)];

            const auto lines = scene_item.find("lines");

            if (lines == scene_item.end() || !lines->is_array()) {
                continue;
            }

            for (const json &line_item : *lines) {
                if (!line_item.is_object()) {
                    continue;
                }

                std::string text_value;

                if (const auto text_field = line_item.find("text");
                    text_field != line_item.end() && text_field->is_string()) {
                    text_value = text_field->get<std::string>();
                }

                const int line_index =
                    script_data.line_add(static_cast<std::size_t>(scene_index),
                                         std::move(text_value));

                script_line &line =
                    entry.lines[static_cast<std::size_t>(line_index)];

                if (const auto music_id = line_item.find("music_id");
                    music_id != line_item.end() && music_id->is_string()) {
                    line.music_id = music_id->get<std::string>();
                }

                if (const auto speaker = line_item.find("speaker");
                    speaker != line_item.end() && speaker->is_string()) {
                    line.speaker = speaker->get<std::string>();
                }

                if (const auto spoken = line_item.find("spoken_text");
                    spoken != line_item.end() && spoken->is_string()) {
                    line.spoken_text = spoken->get<std::string>();
                }

                if (const auto voice = line_item.find("voice");
                    voice != line_item.end() && voice->is_string()) {
                    line.voice = voice->get<std::string>();
                }

                if (const auto voice_ready = line_item.find("voice_ready");
                    voice_ready != line_item.end() &&
                    voice_ready->is_boolean()) {
                    line.voice_ready = voice_ready->get<bool>();
                }

                const auto actors = line_item.find("actors");

                if (actors == line_item.end() || !actors->is_array()) {
                    continue;
                }

                for (const json &actor_item : *actors) {
                    if (line.actors.size() >= script_actor_limit) {
                        break;
                    }

                    if (!actor_item.is_object()) {
                        continue;
                    }

                    const auto character_id = actor_item.find("character_id");
                    const auto expression = actor_item.find("expression");

                    if (character_id == actor_item.end() ||
                        !character_id->is_string() ||
                        expression == actor_item.end() ||
                        !expression->is_string()) {
                        continue;
                    }

                    script_actor actor;
                    actor.character_id = character_id->get<std::string>();
                    actor.expression = expression->get<std::string>();

                    if (const auto position = actor_item.find("position");
                        position != actor_item.end() && position->is_number()) {
                        actor.position = std::clamp(position->get<int>(), 0, 2);
                    }

                    line.actors.push_back(std::move(actor));
                }
            }
        }
    }

    if (!stored_id.empty() && stored_id != dir_id) {
        rewrite_script_voice_paths(script_data, stored_id, dir_id);
        data.script_save(script_data);
    }

    return true;
}

} // namespace

void load_scripts(store &data) {
    const std::string directory =
        engine::platform::file::join(data.user_dir(), "scripts");

    int entry_count = 0;
    char **entries = SDL_GlobDirectory(directory.c_str(), "*", 0, &entry_count);
    sort_entries(entries, entry_count);

    for (int index = 0; entries != nullptr && index < entry_count; ++index) {
        const std::string entry_path =
            engine::platform::file::join(directory, entries[index]);

        SDL_PathInfo info;

        if (SDL_GetPathInfo(entry_path.c_str(), &info) &&
            info.type == SDL_PATHTYPE_DIRECTORY) {
            parse_script(data, entry_path, entries[index]);
        }
    }

    SDL_free(entries);
}

} // namespace mano::game::data
