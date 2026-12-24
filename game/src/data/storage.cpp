#include "manotete/game/data/storage.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/data/entity_paths.h"
#include "manotete/game/data/json_fields.h"
#include "manotete/game/data/model_json.h"
#include "manotete/game/data/storage_json.h"

namespace manotete::game::data {
std::optional<nlohmann::ordered_json>
storage_detail::read_document(const std::string &directory,
                              std::string_view file_name) {
    const std::string path = engine::platform::file::join(
        {.directory = directory, .name = file_name});

    if (!engine::platform::file::file_io::exists(path)) {
        return std::nullopt;
    }

    try {
        nlohmann::ordered_json root = nlohmann::ordered_json::parse(
            engine::platform::file::file_io::read_text(path), nullptr, false);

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

namespace {
using json = nlohmann::ordered_json;
using fields = json_field_reader;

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
    map_data.spawn_scene = std::nullopt;
    return map_data;
}
} // namespace

void storage_detail::parse_color(const json &root, character &out) {
    const auto it = root.find("color");

    if (it == root.end() || !it->is_array() || it->size() != 3) {
        return;
    }

    for (std::size_t channel = 0; channel < 3; ++channel) {
        const json &value = (*it).at(channel);

        if (value.is_number()) {
            const int component = static_cast<int>(value.get<double>());

            out.color.at(channel) =
                static_cast<std::uint8_t>(std::clamp(component, 0, 255));
        }
    }
}

/// Reads the expressions, reporting whether any item predates the per-sprite
/// flag. Such an item falls back to the character-level legacy flag, which
/// itself defaults to a humanoid sprite, so an old document keeps drawing the
/// way it did before the flag moved onto each expression.
/// @param root Root JSON object or directory the walk starts from.
/// @param out Caller-owned result filled on success.
/// @return True when the operation succeeded; false on refusal or failure.
/// @throws std::bad_alloc when allocating state or buffers.
bool storage_detail::parse_expressions(const json &root, character &out) {
    const auto it = root.find("expressions");
    bool legacy = false;

    if (it == root.end() || !it->is_array()) {
        return legacy;
    }

    for (const json &item : *it) {
        if (!item.is_object()) {
            continue;
        }

        const auto expression_name = item.find("name");
        const auto sprite = item.find("sprite");

        if (expression_name == item.end() || !expression_name->is_string() ||
            sprite == item.end() || !sprite->is_string()) {
            continue;
        }

        expression &added = out.expression_add(
            expression_name->get<std::string>(), sprite->get<std::string>());

        if (const auto flag = item.find("non_humanoid");
            flag != item.end() && flag->is_boolean()) {
            added.non_humanoid = flag->get<bool>();
            continue;
        }

        added.non_humanoid = !out.humanoid;
        legacy = true;
    }

    return legacy;
}

void storage_detail::parse_terms(const json &root, character &out) {
    const auto it = root.find("terms");

    if (it == root.end() || !it->is_array()) {
        return;
    }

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

        term *term_data = out.term_add();

        if (term_data == nullptr) {
            break;
        }

        term_data->source = source->get<std::string>();
        term_data->target = target->get<std::string>();
    }
}

void storage_detail::parse_presets(const json &root, character &out) {
    const auto it = root.find("presets");

    if (it == root.end() || !it->is_array()) {
        return;
    }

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
            name_trim(speech).empty() || speech.size() > preset_text_capacity) {
            continue;
        }

        preset *preset_data = out.preset_add();

        if (preset_data == nullptr) {
            break;
        }

        preset_data->name = name;
        preset_data->text = speech;
        fields::read_string(item, "voice", preset_data->voice);
    }
}

/// The folder is the entity's id; a differing JSON id only marks paths that
/// still carry the old prefix. A document that names the framing at the
/// character level, or leaves one of its expressions without a framing of its
/// own, reports itself repaired, because a written character.json now states
/// the framing on every expression and nowhere else.
/// @param root Root JSON object or directory the walk starts from.
/// @param id Widget identifier carrying pressed state across frames.
/// @param out Caller-owned result filled on success.
/// @param changed True to enable changed; false to leave it off.
/// @return True when the operation succeeded; false on refusal or failure.
/// @throws std::bad_alloc when allocating state or buffers.
bool storage_detail::parse_character_fields(const json &root,
                                            std::string_view id, character &out,
                                            bool &changed) {
    if (!root.is_object()) {
        return false;
    }

    out = reset_character(id);
    changed = false;
    character &character_data = out;

    const bool legacy_humanoid = root.contains("humanoid");

    std::string stored_id;
    fields::read_string(root, "id", stored_id);
    fields::read_string(root, "name", character_data.name);
    storage_detail::parse_color(root, character_data);

    if (const auto it = root.find("gender");
        it != root.end() && it->is_number()) {
        character_data.gender =
            static_cast<gender_kind>(std::clamp(it->get<int>(), 0, 2));
    }

    fields::read_boolean(root, "humanoid", character_data.humanoid);

    if (const auto it = root.find("tts_language");
        it != root.end() && it->is_number()) {
        character_data.speech_language = static_cast<tts_language>(std::clamp(
            it->get<int>(), 0, static_cast<int>(tts_language::Count) - 1));
    }

    fields::read_string(root, "voice", character_data.voice);

    fields::read_string(root, "fish_audio_voice",
                        character_data.fish_audio_voice);

    fields::read_string(root, "persona", character_data.persona);

    const bool legacy_expressions =
        storage_detail::parse_expressions(root, character_data);

    storage_detail::parse_terms(root, character_data);
    storage_detail::parse_presets(root, character_data);

    if (!stored_id.empty() && stored_id != id) {
        const id_pair rename{stored_id, std::string(id)};
        entity_paths::rewrite_character_paths(character_data, rename);
        changed = true;
    }

    if (legacy_humanoid || legacy_expressions) {
        changed = true;
    }

    return true;
}

bool storage_detail::parse_character(const std::string &directory,
                                     std::string_view id, character &out,
                                     bool &changed) {
    const std::optional<json> document =
        storage_detail::read_document(directory, "character.json");

    if (!document) {
        return false;
    }

    return storage_detail::parse_character_fields(*document, id, out, changed);
}

/// An edge waits because a scene may name an adjacency to a scene that has
/// not been parsed yet; the pairs apply once every scene exists.
struct adjacency_edge {
    std::size_t scene_index;
    int other_index;
};

struct scene_entry_parser {
    static void parse(const json &item, map &map_data,
                      std::vector<adjacency_edge> &edges);
};

void scene_entry_parser::parse(const json &item, map &map_data,
                               std::vector<adjacency_edge> &edges) {
    const auto scene_name = item.find("name");

    const int scene_index = map_data.scene_add(
        scene_name != item.end() && scene_name->is_string()
            ? scene_name->get<std::string>()
            : std::string(engine::i18n::tr(engine::i18n::key::labelScene)),
        {.position = {0.0F, 0.0F, 0.0F}, .yaw = 0.0F});

    if (scene_index < 0) {
        return;
    }

    scene &scene_data =
        map_data.scenes.at(static_cast<std::size_t>(scene_index));

    fields::read_string(item, "image", scene_data.image);

    if (const auto position = item.find("position"); position != item.end() &&
                                                     position->is_array() &&
                                                     position->size() == 3) {
        for (std::size_t axis = 0; axis < 3; ++axis) {
            const json &value = (*position).at(axis);

            scene_data.position.at(axis) =
                value.is_number() ? static_cast<float>(value.get<double>())
                                  : 0.0F;
        }
    }

    fields::read_number(item, "yaw", scene_data.yaw);
    fields::read_boolean(item, "indoor_echo", scene_data.indoor_echo);
    fields::read_string(item, "music_id", scene_data.music_id);

    const auto adjacent = item.find("adjacent");

    if (adjacent == item.end() || !adjacent->is_array()) {
        return;
    }

    for (const json &value : *adjacent) {
        if (!value.is_number()) {
            continue;
        }

        const int other_index = value.get<int>();

        if (other_index < 0 || other_index == scene_index) {
            continue;
        }

        edges.push_back({
            .scene_index = static_cast<std::size_t>(scene_index),
            .other_index = other_index,
        });
    }
}

void storage_detail::parse_musics(const json &root, map &out) {
    const auto musics = root.find("musics");

    if (musics == root.end() || !musics->is_array()) {
        return;
    }

    out.musics.reserve(musics->size());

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
        fields::read_string(item, "name", music.name);

        if (const auto gain = item.find("gain");
            gain != item.end() && gain->is_number()) {
            music.gain =
                static_cast<float>(std::clamp(gain->get<double>(), 0.0, 16.0));
        }

        fields::read_boolean(item, "global", music.global);

        out.musics.push_back(std::move(music));
    }
}

bool storage_detail::parse_map_fields(const json &root, std::string_view id,
                                      map &out, bool &changed) {
    if (!root.is_object()) {
        return false;
    }

    out = reset_map(id);
    changed = false;
    map &map_data = out;

    std::string stored_id;
    fields::read_string(root, "id", stored_id);
    fields::read_string(root, "name", map_data.name);
    fields::read_string(root, "thumbnail", map_data.thumbnail);
    fields::read_string(root, "background", map_data.background);
    // -1 is the stored contract value for "no spawn scene"; read through it.
    int stored_spawn = data::no_spawn_scene_value;

    fields::read_int(root, "spawn_scene", stored_spawn);

    if (stored_spawn >= 0) {
        map_data.spawn_scene = stored_spawn;
    }

    std::vector<adjacency_edge> edges;
    const auto scenes = root.find("scenes");

    if (scenes != root.end() && scenes->is_array()) {
        for (const json &item : *scenes) {
            if (item.is_object()) {
                scene_entry_parser::parse(item, map_data, edges);
            }
        }
    }

    for (const adjacency_edge &edge : edges) {
        map_data.scene_add_adjacent(edge.scene_index,
                                    static_cast<std::size_t>(edge.other_index));
    }

    storage_detail::parse_musics(root, map_data);

    if (!map_data.spawn_scene.has_value() && !map_data.scenes.empty()) {
        map_data.spawn_scene = 0;
    }

    if (map_data.spawn_scene.has_value() &&
        static_cast<std::size_t>(*map_data.spawn_scene) >=
            map_data.scenes.size()) {
        map_data.spawn_scene =
            map_data.scenes.empty()
                ? std::optional<int>{}
                : std::optional<int>{static_cast<int>(map_data.scenes.size()) -
                                     1};
    }

    if (!stored_id.empty() && stored_id != id) {
        const id_pair rename{stored_id, std::string(id)};
        entity_paths::rewrite_map_paths(map_data, rename);
        changed = true;
    }

    return true;
}

bool storage_detail::parse_map(const std::string &directory,
                               std::string_view id, map &out, bool &changed) {
    const std::optional<json> document =
        storage_detail::read_document(directory, "map.json");

    if (!document) {
        return false;
    }

    return storage_detail::parse_map_fields(*document, id, out, changed);
}

void storage_io::load_characters(store &data) {
    const std::string directory = engine::platform::file::join(
        {.directory = data.user_dir(), .name = "characters"});

    for (const std::string &entry : engine::platform::file::file_io::entries(
             directory, "*",
             engine::platform::file::entry_filter::Directories)) {
        const std::string entry_path = engine::platform::file::join(
            {.directory = directory, .name = entry});

        character parsed;
        bool repaired = false;

        if (storage_detail::parse_character(entry_path, entry, parsed,
                                            repaired)) {
            if (repaired) {
                std::ignore = data.character_save(parsed);
            }

            data.characters().push_back(std::move(parsed));
        }
    }
}

void storage_io::load_maps(store &data) {
    const std::string directory = engine::platform::file::join(
        {.directory = data.user_dir(), .name = "maps"});

    for (const std::string &entry : engine::platform::file::file_io::entries(
             directory, "*",
             engine::platform::file::entry_filter::Directories)) {
        const std::string entry_path = engine::platform::file::join(
            {.directory = directory, .name = entry});

        map parsed;
        bool repaired = false;

        if (storage_detail::parse_map(entry_path, entry, parsed, repaired)) {
            if (repaired) {
                std::ignore = data.map_save(parsed);
            }

            data.maps().push_back(std::move(parsed));
        }
    }
}

std::optional<std::size_t> store::character_reload(const std::string &id) {
    character parsed;
    bool repaired = false;

    if (!storage_detail::parse_character(path("characters/" + id), id, parsed,
                                         repaired)) {
        return {};
    }

    if (repaired) {
        std::ignore = character_save(parsed);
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

std::optional<std::size_t> store::map_reload(const std::string &id) {
    map parsed;
    bool repaired = false;

    if (!storage_detail::parse_map(path("maps/" + id), id, parsed, repaired)) {
        return {};
    }

    if (repaired) {
        std::ignore = map_save(parsed);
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

bool storage_detail::character_from_json(const json &root, std::string_view id,
                                         character &out) {
    bool repaired = false;
    return storage_detail::parse_character_fields(root, id, out, repaired);
}

bool storage_detail::map_from_json(const json &root, std::string_view id,
                                   map &out) {
    bool repaired = false;
    return storage_detail::parse_map_fields(root, id, out, repaired);
}

json storage_detail::map_document_to_json(const map &map_data) {
    json root;
    root.update({{"id", map_data.id}});
    root.update({{"name", map_data.name}});
    root.update({{"thumbnail", map_data.thumbnail}});
    root.update({{"background", map_data.background}});

    // -1 is the stored contract value for "no spawn scene".
    root.update(
        {{"spawn_scene", map_data.spawn_scene.value_or(no_spawn_scene_value)}});

    json scenes = json::array();

    std::ranges::transform(map_data.scenes, std::back_inserter(scenes),
                           [](const scene &scene_data) {
                               return model_json::scene_to_json(scene_data);
                           });

    root.update({{"scenes", std::move(scenes)}});

    json musics = json::array();

    std::ranges::transform(map_data.musics, std::back_inserter(musics),
                           [](const music_track &music) {
                               return model_json::music_to_json(music);
                           });

    root.update({{"musics", std::move(musics)}});
    return root;
}
} // namespace manotete::game::data
