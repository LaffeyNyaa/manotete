#include "manotete/game/script/package.h"

#include <algorithm>
#include <filesystem>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/archive.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/naming.h"
#include "manotete/game/data/script.h"

namespace manotete::game::script {

namespace {

namespace fs = std::filesystem;

using json = nlohmann::ordered_json;
using engine::platform::file::native_path;

constexpr int package_version = 1;
constexpr const char *manifest_name = "manifest.json";
constexpr const char *asset_prefix = "assets/";

struct pending_write {
    std::string path;
    bool had_original = false;
    std::vector<std::uint8_t> original;
};

package_result fail(std::string_view key) {
    package_result result;
    result.error = std::string(engine::i18n::tr(key));
    return result;
}

/** Fills the single `%s` of a localized message with an entity name. */
package_result fail_named(std::string_view key, const std::string &name) {
    package_result result;
    result.error = engine::i18n::format(key, name.c_str());
    return result;
}

bool ensure_parent(const std::string &file_path) {
    std::error_code error;
    fs::create_directories(native_path(file_path).parent_path(), error);
    return !error;
}

bool write_bytes(const std::string &path,
                 const std::vector<std::uint8_t> &bytes) {
    if (!ensure_parent(path)) {
        return false;
    }

    try {
        engine::platform::file::write_atomic(path, bytes.data(), bytes.size());
    } catch (const std::exception &) {
        return false;
    }

    return true;
}

json script_to_json(const data::script_document &script) {
    json root;
    root["id"] = script.id;
    root["name"] = script.name;
    root["map_id"] = script.map_id;

    json scenes = json::array();

    for (const data::script_scene_entry &entry : script.scenes) {
        json scene_item;
        scene_item["name"] = entry.name;
        scene_item["map_scene"] = entry.map_scene;

        json lines = json::array();

        for (const data::script_line &line : entry.lines) {
            json line_item;
            line_item["text"] = line.text;
            line_item["speaker"] = line.speaker;
            line_item["spoken_text"] = line.spoken_text;
            line_item["voice"] = line.voice;
            line_item["voice_ready"] = line.voice_ready;
            line_item["tone"] = static_cast<int>(line.tone);
            line_item["music_id"] = line.music_id;

            json actors = json::array();

            for (const data::script_actor &actor : line.actors) {
                json actor_item;
                actor_item["character_id"] = actor.character_id;
                actor_item["expression"] = actor.expression;
                actor_item["position"] = actor.position;
                actors.push_back(std::move(actor_item));
            }

            line_item["actors"] = std::move(actors);
            lines.push_back(std::move(line_item));
        }

        scene_item["lines"] = std::move(lines);
        scenes.push_back(std::move(scene_item));
    }

    root["scenes"] = std::move(scenes);
    return root;
}

json map_to_json(const data::map *map_data) {
    json root = json::object();

    if (map_data == nullptr) {
        return root;
    }

    root["id"] = map_data->id;
    root["name"] = map_data->name;
    root["thumbnail"] = map_data->thumbnail;
    root["spawn_scene"] = map_data->spawn_scene;

    json scenes = json::array();

    for (const data::scene &scene_data : map_data->scenes) {
        json item;
        item["name"] = scene_data.name;
        item["image"] = scene_data.image;

        item["position"] =

            json::array({scene_data.position[0], scene_data.position[1],
                         scene_data.position[2]});

        item["yaw"] = scene_data.yaw;
        item["indoor_echo"] = scene_data.indoor_echo;
        item["adjacent"] = scene_data.adjacent;
        item["music_id"] = scene_data.music_id;
        scenes.push_back(std::move(item));
    }

    root["scenes"] = std::move(scenes);

    json musics = json::array();

    for (const data::music_track &music : map_data->musics) {
        json item;
        item["id"] = music.id;
        item["name"] = music.name;
        item["rel"] = music.rel;
        item["gain"] = music.gain;
        item["global"] = music.global;
        musics.push_back(std::move(item));
    }

    root["musics"] = std::move(musics);
    return root;
}

const data::map *find_map(const data::store &data, const std::string &id) {
    for (const data::map &map_data : data.maps()) {
        if (map_data.id == id) {
            return &map_data;
        }
    }

    return nullptr;
}

bool script_from_json(const json &root, data::script_document &out) {
    if (!root.is_object()) {
        return false;
    }

    data::script_document result;
    result.name = std::string(engine::i18n::tr(engine::i18n::key::scriptNew));

    if (const auto it = root.find("id"); it != root.end() && it->is_string()) {
        result.id = it->get<std::string>();
    }

    if (const auto it = root.find("name");
        it != root.end() && it->is_string()) {
        result.name = it->get<std::string>();
    }

    if (const auto it = root.find("map_id");
        it != root.end() && it->is_string()) {
        result.map_id = it->get<std::string>();
    }

    const auto scenes = root.find("scenes");

    if (scenes != root.end() && scenes->is_array()) {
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
                result.scene_add(std::move(scene_name), map_scene);

            data::script_scene_entry &entry =
                result.scenes[static_cast<std::size_t>(scene_index)];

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
                    result.line_add(static_cast<std::size_t>(scene_index),
                                    std::move(text_value));

                data::script_line &line =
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

                if (const auto ready = line_item.find("voice_ready");
                    ready != line_item.end() && ready->is_boolean()) {
                    line.voice_ready = ready->get<bool>();
                }

                if (const auto tone = line_item.find("tone");
                    tone != line_item.end() && tone->is_number_integer()) {
                    const int value = tone->get<int>();

                    if (value >= 0 &&
                        value < static_cast<int>(data::tts_tone::Count)) {
                        line.tone = static_cast<data::tts_tone>(value);
                    }
                }

                const auto actors = line_item.find("actors");

                if (actors == line_item.end() || !actors->is_array()) {
                    continue;
                }

                for (const json &actor_item : *actors) {
                    if (line.actors.size() >= data::script_actor_limit) {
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

                    data::script_actor actor;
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

    out = std::move(result);
    return true;
}

void rollback_writes(std::vector<pending_write> &writes) {
    for (auto it = writes.rbegin(); it != writes.rend(); ++it) {
        if (it->had_original) {
            try {
                engine::platform::file::write_atomic(
                    it->path, it->original.data(), it->original.size());
            } catch (const std::exception &) {
                // The engine already reported this restore, and the remaining
                // files still need theirs, so the rollback keeps going.
            }
        } else {
            engine::platform::file::remove(it->path);
        }
    }
}

} // namespace

package_result export_script(const data::store &data,
                             const data::script_document &script,
                             const std::string &output_path) {
    const std::vector<std::string> assets = data::script_assets(script, data);

    std::vector<engine::platform::archive::entry> entries;
    json asset_list = json::array();

    for (const std::string &relative : assets) {
        std::vector<std::uint8_t> bytes;

        try {
            bytes = engine::platform::file::read(data.path(relative));
        } catch (const std::exception &) {
            return fail(engine::i18n::key::scriptErrorAsset);
        }

        entries.push_back(
            {std::string(asset_prefix) + relative, std::move(bytes)});

        asset_list.push_back(relative);
    }

    json manifest;
    manifest["version"] = package_version;
    manifest["script"] = script_to_json(script);
    manifest["map"] = map_to_json(find_map(data, script.map_id));
    manifest["assets"] = std::move(asset_list);

    const std::string manifest_text = manifest.dump(4);
    std::vector<engine::platform::archive::entry> package_entries;

    package_entries.push_back(

        {manifest_name, std::vector<std::uint8_t>(manifest_text.begin(),
                                                  manifest_text.end())});

    for (engine::platform::archive::entry &entry : entries) {
        package_entries.push_back(std::move(entry));
    }

    const fs::path output = native_path(output_path);
    std::error_code error;
    fs::create_directories(output.parent_path(), error);

    // Staged next to the target and renamed over it, so an interrupted write
    // keeps the previous package instead of truncating it.
    const std::string temporary =
        engine::platform::file::temp_path(output_path);

    if (!engine::platform::archive::write(temporary, package_entries)) {
        engine::platform::file::remove(temporary);
        return fail(engine::i18n::key::scriptErrorSave);
    }

    if (!engine::platform::file::rename(temporary, output_path)) {
        engine::platform::file::remove(temporary);
        return fail(engine::i18n::key::scriptErrorSave);
    }

    package_result result;
    result.ok = true;
    return result;
}

package_result stage_script_import(const data::store &data,
                                   const std::string &package_path,
                                   data::script_document &document,
                                   std::string &imported_id) {
    std::vector<engine::platform::archive::entry> entries;

    if (!engine::platform::archive::read(package_path, entries)) {
        return fail(engine::i18n::key::scriptErrorInvalidPackage);
    }

    const auto manifest_entry =
        std::find_if(entries.begin(), entries.end(),
                     [](const engine::platform::archive::entry &entry) {
                         return entry.name == manifest_name;
                     });

    if (manifest_entry == entries.end()) {
        return fail(engine::i18n::key::scriptErrorInvalidPackage);
    }

    json manifest;

    try {
        manifest = json::parse(manifest_entry->bytes.begin(),
                               manifest_entry->bytes.end());
    } catch (const std::exception &) {
        return fail(engine::i18n::key::scriptErrorInvalidPackage);
    }

    const auto version = manifest.find("version");
    const auto script_json = manifest.find("script");
    const auto map_json = manifest.find("map");
    const auto assets_json = manifest.find("assets");

    if (!manifest.is_object() || version == manifest.end() ||
        !version->is_number() || version->get<int>() != package_version ||
        script_json == manifest.end() || !script_json->is_object() ||
        map_json == manifest.end() || !map_json->is_object() ||
        assets_json == manifest.end() || !assets_json->is_array()) {
        return fail(engine::i18n::key::scriptErrorInvalidPackage);
    }

    data::script_document imported;

    if (!script_from_json(*script_json, imported)) {
        return fail(engine::i18n::key::scriptErrorInvalidPackage);
    }

    const std::string destination = data::name_trim(imported.name);

    if (destination.empty()) {
        return fail(engine::i18n::key::errNameEmpty);
    }

    if (!data::name_usable(destination)) {
        return fail_named(engine::i18n::key::packageErrorName, destination);
    }

    if (!data::script_name_available(data, destination) ||
        engine::platform::file::exists(engine::platform::file::join(
            data.user_dir(), "scripts/" + destination))) {
        return fail(engine::i18n::key::scriptErrorNameTaken);
    }

    std::string old_map_id;
    std::string new_map_id;

    if (const auto field = map_json->find("id");
        field != map_json->end() && field->is_string()) {
        old_map_id = field->get<std::string>();
    }

    if (const auto field = map_json->find("name");
        field != map_json->end() && field->is_string()) {
        new_map_id = data::name_trim(field->get<std::string>());
    }

    if (!new_map_id.empty() && !data::name_usable(new_map_id)) {
        return fail_named(engine::i18n::key::packageErrorName, new_map_id);
    }

    std::vector<std::string> asset_paths;
    std::vector<std::pair<std::string, std::vector<std::uint8_t>>> payloads;

    for (const json &item : *assets_json) {
        if (!item.is_string()) {
            return fail(engine::i18n::key::scriptErrorInvalidPackage);
        }

        const std::string relative = item.get<std::string>();

        if (!engine::platform::archive::safe_relative(relative)) {
            return fail(engine::i18n::key::scriptErrorInvalidPackage);
        }

        if (std::find(asset_paths.begin(), asset_paths.end(), relative) !=
            asset_paths.end()) {
            continue;
        }

        const std::string entry_name = std::string(asset_prefix) + relative;

        const auto asset = std::find_if(
            entries.begin(), entries.end(),
            [&entry_name](const engine::platform::archive::entry &e) {
                return e.name == entry_name;
            });

        if (asset == entries.end()) {
            return fail(engine::i18n::key::scriptErrorInvalidPackage);
        }

        asset_paths.push_back(relative);

        payloads.push_back({relative, std::move(asset->bytes)});
    }

    const std::string old_id = imported.id;
    imported.id = destination;
    imported.name = destination;

    if (!old_map_id.empty() && !new_map_id.empty() &&
        imported.map_id == old_map_id) {
        imported.map_id = new_map_id;
    }

    for (data::script_scene_entry &scene : imported.scenes) {
        for (data::script_line &line : scene.lines) {
            line.voice =
                data::rewrite_path_prefix(line.voice, "scripts/" + old_id + "/",
                                          "scripts/" + destination + "/");
        }
    }

    for (auto &payload : payloads) {
        payload.first =
            data::rewrite_path_prefix(payload.first, "scripts/" + old_id + "/",
                                      "scripts/" + destination + "/");

        if (!old_map_id.empty() && !new_map_id.empty()) {
            payload.first = data::rewrite_path_prefix(
                payload.first, "maps/" + old_map_id + "/",
                "maps/" + new_map_id + "/");
        }
    }

    const std::string temporary_dir = engine::platform::file::join(
        data.user_dir(),
        ".manotetescript_import_" + engine::platform::file::random_token(16));

    if (!engine::platform::file::make_dir(temporary_dir)) {
        return fail(engine::i18n::key::scriptErrorLoad);
    }

    bool assembled = true;

    for (const auto &payload : payloads) {
        if (!write_bytes(
                engine::platform::file::join(temporary_dir, payload.first),
                payload.second)) {
            assembled = false;
            break;
        }
    }

    json stored = script_to_json(imported);
    const std::string stored_text = stored.dump(4);

    if (assembled &&
        !write_bytes(engine::platform::file::join(temporary_dir,
                                                  "scripts/" + destination +
                                                      "/script.json"),
                     std::vector<std::uint8_t>(stored_text.begin(),
                                               stored_text.end()))) {
        assembled = false;
    }

    if (!assembled) {
        engine::platform::file::remove_tree(temporary_dir);
        return fail(engine::i18n::key::scriptErrorLoad);
    }

    std::vector<pending_write> writes;
    writes.reserve(payloads.size() + 1U);

    bool committed = true;

    auto stage = [&data, &temporary_dir, &writes,
                  &committed](const std::string &relative) {
        if (!committed) {
            return;
        }

        const std::string final_path = data.path(relative);
        pending_write write;
        write.path = final_path;

        try {
            if (engine::platform::file::exists(final_path)) {
                write.had_original = true;
                write.original = engine::platform::file::read(final_path);
            }
        } catch (const std::exception &) {
            committed = false;
            return;
        }

        std::vector<std::uint8_t> bytes;

        try {
            bytes = engine::platform::file::read(
                engine::platform::file::join(temporary_dir, relative));
        } catch (const std::exception &) {
            committed = false;
            return;
        }

        // Recorded before the write so a partial file is rolled back too.
        writes.push_back(std::move(write));

        if (!write_bytes(final_path, bytes)) {
            committed = false;
        }
    };

    for (const auto &payload : payloads) {
        stage(payload.first);
    }

    stage("scripts/" + destination + "/script.json");

    if (!committed) {
        rollback_writes(writes);
        engine::platform::file::remove_tree(temporary_dir);
        return fail(engine::i18n::key::scriptErrorSave);
    }

    engine::platform::file::remove_tree(temporary_dir);

    document = std::move(imported);
    imported_id = destination;

    package_result result;
    result.ok = true;
    return result;
}

package_result import_script(data::store &data, const std::string &package_path,
                             std::string &imported_id) {
    data::script_document imported;

    const package_result result =
        stage_script_import(data, package_path, imported, imported_id);

    if (result.ok) {
        data.scripts().push_back(std::move(imported));
    }

    return result;
}

} // namespace manotete::game::script
