#include "mano/game/data/model.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <memory>
#include <string>
#include <string_view>

#include <SDL3/SDL.h>
#include <nlohmann/json.hpp>

#include "mano/engine/i18n/locale.h"
#include "mano/engine/platform/file.h"

#include "mano/game/data/storage.h"

namespace mano::game::data {

namespace {

void next_id(std::string &out, const char *prefix,
             const std::vector<const char *> &existing) {
    for (std::size_t candidate = 1;; ++candidate) {
        char buffer[id_capacity];
        SDL_snprintf(buffer, sizeof(buffer), "%s_%03zu", prefix, candidate);
        bool used = false;

        for (const char *id : existing) {
            if (id != nullptr && SDL_strcmp(id, buffer) == 0) {
                used = true;
                break;
            }
        }

        if (!used) {
            out = buffer;
            return;
        }
    }
}

bool ascii_space(char value) {
    return value == ' ' || value == '\t' || value == '\n' || value == '\r' ||
           value == '\f' || value == '\v';
}

char ascii_lower(char value) {
    return value >= 'A' && value <= 'Z' ? static_cast<char>(value + ('a' - 'A'))
                                        : value;
}

template <typename entity>
bool name_taken(const std::vector<entity> &items, std::string_view name,
                std::string_view except_id) {
    const std::string candidate = name_folded(name);

    if (candidate.empty()) {
        return false;
    }

    for (const entity &item : items) {
        if (!except_id.empty() && item.id == except_id) {
            continue;
        }

        if (name_folded(item.name) == candidate) {
            return true;
        }
    }

    return false;
}

/** The next free name for a new entity: `base`, then `base 2`, `base 3` and so
    on, so repeated creation never writes a duplicate. */
template <typename entity>
std::string free_name(const std::vector<entity> &items,
                      const std::string &base) {
    std::string candidate = base;

    if (!name_taken(items, candidate, {})) {
        return candidate;
    }

    for (std::size_t suffix = 2;; ++suffix) {
        candidate = base + ' ' + std::to_string(suffix);

        if (!name_taken(items, candidate, {})) {
            return candidate;
        }
    }
}

const char *const tts_codes[] = {
    "", "zh", "en", "de", "it", "pt", "es", "ja", "ko", "fr", "ru",
};

const char *const tts_names[] = {
    nullptr,   "Chinese",  "English", "German", "Italian", "Portuguese",
    "Spanish", "Japanese", "Korean",  "French", "Russian",
};

constexpr std::string_view tts_labels[] = {
    engine::i18n::key::langOriginal, engine::i18n::key::langChinese,
    engine::i18n::key::langEnglish,  engine::i18n::key::langGerman,
    engine::i18n::key::langItalian,  engine::i18n::key::langPortuguese,
    engine::i18n::key::langSpanish,  engine::i18n::key::langJapanese,
    engine::i18n::key::langKorean,   engine::i18n::key::langFrench,
    engine::i18n::key::langRussian,
};

} // namespace

expression &character::expression_add(const std::string &expression_name,
                                      const std::string &expression_sprite) {
    expressions.push_back(expression{expression_name, expression_sprite});
    return expressions.back();
}

void character::expression_remove(std::size_t index) {
    if (index >= expressions.size()) {
        return;
    }

    expressions.erase(expressions.begin() + static_cast<long>(index));
}

void character::expression_move(std::size_t from, std::size_t to) {
    if (from >= expressions.size() || to >= expressions.size() || from == to) {
        return;
    }

    expression moved = expressions[from];
    expressions.erase(expressions.begin() + static_cast<long>(from));

    expressions.insert(expressions.begin() + static_cast<long>(to),
                       std::move(moved));
}

term *character::term_add() {
    if (terms.size() >= term_capacity) {
        return nullptr;
    }

    terms.emplace_back();
    return &terms.back();
}

void character::term_remove(std::size_t index) {
    if (index >= terms.size()) {
        return;
    }

    terms.erase(terms.begin() + static_cast<long>(index));
}

void scene::add_adjacent(std::size_t other) {
    const int value = static_cast<int>(other);

    for (int index : adjacent) {
        if (index == value) {
            return;
        }
    }

    adjacent.push_back(value);
}

void scene::remove_adjacent(std::size_t other) {
    const int value = static_cast<int>(other);

    for (std::size_t index = 0; index < adjacent.size();) {
        if (adjacent[index] == value) {
            adjacent.erase(adjacent.begin() + static_cast<long>(index));
        } else {
            ++index;
        }
    }
}

void scene::move_adjacent(std::size_t from, std::size_t to) {
    if (from >= adjacent.size() || to >= adjacent.size() || from == to) {
        return;
    }

    const int moved = adjacent[from];
    adjacent.erase(adjacent.begin() + static_cast<long>(from));
    adjacent.insert(adjacent.begin() + static_cast<long>(to), moved);
}

bool scene::is_adjacent(std::size_t other) const {
    const int value = static_cast<int>(other);

    for (int index : adjacent) {
        if (index == value) {
            return true;
        }
    }

    return false;
}

int map::scene_add(const std::string &scene_name, float x, float y, float z,
                   float yaw) {
    scene scene_data;
    scene_data.name = scene_name;
    scene_data.position = {x, y, z};
    scene_data.yaw = yaw;
    scenes.push_back(std::move(scene_data));
    return static_cast<int>(scenes.size() - 1);
}

void map::scene_remove(std::size_t index) {
    if (index >= scenes.size()) {
        return;
    }

    scenes.erase(scenes.begin() + static_cast<long>(index));

    for (scene &scene_data : scenes) {
        std::vector<int> kept;
        kept.reserve(scene_data.adjacent.size());

        for (int other : scene_data.adjacent) {
            if (static_cast<std::size_t>(other) == index) {
                continue;
            }

            kept.push_back(other > static_cast<int>(index) ? other - 1 : other);
        }

        scene_data.adjacent = std::move(kept);
    }

    if (spawn_scene == static_cast<int>(index)) {
        spawn_scene = !scenes.empty() ? 0 : -1;
    } else if (spawn_scene > static_cast<int>(index)) {
        --spawn_scene;
    }

    if (spawn_scene >= 0 &&
        static_cast<std::size_t>(spawn_scene) >= scenes.size()) {
        spawn_scene =
            !scenes.empty() ? static_cast<int>(scenes.size()) - 1 : -1;
    }
}

const char *tts_code(tts_language lang) {
    const auto index = static_cast<std::size_t>(lang);

    if (index >= sizeof(tts_codes) / sizeof(tts_codes[0])) {
        return nullptr;
    }

    return tts_codes[index];
}

const char *tts_name(tts_language lang) {
    const auto index = static_cast<std::size_t>(lang);

    if (index >= sizeof(tts_names) / sizeof(tts_names[0])) {
        return nullptr;
    }

    return tts_names[index];
}

const char *tts_label(tts_language lang) {
    const auto index = static_cast<std::size_t>(lang);

    if (index >= std::size(tts_labels)) {
        return "";
    }

    return engine::i18n::tr(tts_labels[index]).data();
}

std::string floor_label(float y) {
    const float level = y / floor_height;
    const float surface = level >= 0.0f ? level + 1.0f : -level;
    const char *prefix = level >= 0.0f ? "" : "B";
    const float rounded = SDL_roundf(surface);

    char buffer[32];

    if (std::fabs(surface - rounded) < 0.05f) {
        SDL_snprintf(buffer, sizeof(buffer), "%s%dF", prefix, (int)rounded);
    } else {
        SDL_snprintf(buffer, sizeof(buffer), "%s%.1fF", prefix,
                     static_cast<double>(surface));
    }

    return buffer;
}

std::string name_trim(std::string_view name) {
    std::size_t begin = 0;

    while (begin < name.size() && ascii_space(name[begin])) {
        ++begin;
    }

    std::size_t end = name.size();

    while (end > begin && ascii_space(name[end - 1])) {
        --end;
    }

    return std::string(name.substr(begin, end - begin));
}

std::string name_folded(std::string_view name) {
    std::string result = name_trim(name);

    for (char &value : result) {
        value = ascii_lower(value);
    }

    return result;
}

std::vector<float> map::floors() const {
    std::vector<int> levels;
    levels.reserve(scenes.size());

    for (const scene &scene_data : scenes) {
        levels.push_back(static_cast<int>(
            std::lround(scene_data.position[1] / floor_height)));
    }

    std::sort(levels.begin(), levels.end());
    levels.erase(std::unique(levels.begin(), levels.end()), levels.end());

    std::vector<float> floors;
    floors.reserve(levels.size());

    for (int level : levels) {
        floors.push_back(static_cast<float>(level) * floor_height);
    }

    return floors;
}

int map::music_add(const music_track &track) {
    musics.push_back(track);
    return static_cast<int>(musics.size() - 1);
}

void map::music_remove(std::size_t index) {
    if (index >= musics.size()) {
        return;
    }

    musics.erase(musics.begin() + static_cast<long>(index));
}

std::size_t map::music_index(const std::string &track_id) const {
    for (std::size_t index = 0; index < musics.size(); ++index) {
        if (musics[index].id == track_id) {
            return index;
        }
    }

    return SIZE_MAX;
}

struct store::impl {
    std::string user_dir;
    std::vector<character> characters;
    std::vector<map> maps;
    std::vector<script_document> scripts;
};

store::store(const std::string &user) : impl_(std::make_unique<impl>()) {
    impl_->user_dir = user;
    load_characters(*this);
    load_maps(*this);
    load_scripts(*this);
}

store::~store() = default;

const std::string &store::user_dir() const { return impl_->user_dir; }

std::vector<character> &store::characters() { return impl_->characters; }

const std::vector<character> &store::characters() const {
    return impl_->characters;
}

std::vector<map> &store::maps() { return impl_->maps; }

const std::vector<map> &store::maps() const { return impl_->maps; }

std::vector<script_document> &store::scripts() { return impl_->scripts; }

const std::vector<script_document> &store::scripts() const {
    return impl_->scripts;
}

character &store::character_create() {
    std::vector<const char *> ids;
    ids.reserve(impl_->characters.size() + 1);

    for (const character &character_data : impl_->characters) {
        ids.push_back(character_data.id.c_str());
    }

    std::string id;
    next_id(id, "char", ids);

    const std::string name = free_name(
        impl_->characters,
        std::string(engine::i18n::tr(engine::i18n::key::characterNew)));

    character &created = impl_->characters.emplace_back();
    created.id = id;
    created.name = name;

    created.color = {140, 160, 255};
    created.gender = gender_kind::Other;
    created.speech_language = tts_language::Original;

    engine::platform::file::make_dir(character_dir(created));
    character_save(created);
    return created;
}

void store::character_save(const character &character_data) {
    nlohmann::ordered_json root;
    root["id"] = character_data.id;
    root["name"] = character_data.name;

    root["color"] = nlohmann::ordered_json::array({character_data.color[0],
                                                   character_data.color[1],
                                                   character_data.color[2]});

    root["gender"] = static_cast<int>(character_data.gender);
    root["tts_language"] = static_cast<int>(character_data.speech_language);
    root["voice"] = character_data.voice;

    nlohmann::ordered_json expressions = nlohmann::ordered_json::array();

    for (const expression &expression_data : character_data.expressions) {
        nlohmann::ordered_json item;
        item["name"] = expression_data.name;
        item["sprite"] = expression_data.sprite;
        expressions.push_back(std::move(item));
    }

    root["expressions"] = std::move(expressions);

    nlohmann::ordered_json terms = nlohmann::ordered_json::array();

    for (const term &term_data : character_data.terms) {
        nlohmann::ordered_json item;
        item["source"] = term_data.source;
        item["target"] = term_data.target;
        terms.push_back(std::move(item));
    }

    root["terms"] = std::move(terms);

    const std::string path = engine::platform::file::join(
        character_dir(character_data), "character.json");

    engine::platform::file::write_text(path, root.dump(4));
}

bool store::character_delete(std::size_t index) {
    if (index >= impl_->characters.size()) {
        return false;
    }

    engine::platform::file::remove_tree(
        character_dir(impl_->characters[index]));

    impl_->characters.erase(impl_->characters.begin() +
                            static_cast<long>(index));

    return true;
}

map &store::map_create() {
    std::vector<const char *> ids;
    ids.reserve(impl_->maps.size() + 1);

    for (const map &map_data : impl_->maps) {
        ids.push_back(map_data.id.c_str());
    }

    std::string id;
    next_id(id, "map", ids);

    const std::string name = free_name(
        impl_->maps, std::string(engine::i18n::tr(engine::i18n::key::mapNew)));

    map &created = impl_->maps.emplace_back();
    created.id = id;
    created.name = name;
    created.spawn_scene = -1;

    engine::platform::file::make_dir(map_dir(created));
    map_save(created);
    return created;
}

void store::map_save(const map &map_data) {
    nlohmann::ordered_json root;
    root["id"] = map_data.id;
    root["name"] = map_data.name;
    root["thumbnail"] = map_data.thumbnail;
    root["spawn_scene"] = map_data.spawn_scene;

    nlohmann::ordered_json scenes = nlohmann::ordered_json::array();

    for (const scene &scene_data : map_data.scenes) {
        nlohmann::ordered_json item;
        item["name"] = scene_data.name;
        item["image"] = scene_data.image;

        item["position"] = nlohmann::ordered_json::array(

            {scene_data.position[0], scene_data.position[1],
             scene_data.position[2]});

        item["yaw"] = scene_data.yaw;
        item["indoor_echo"] = scene_data.indoor_echo;
        item["adjacent"] = scene_data.adjacent;
        item["music_id"] = scene_data.music_id;
        scenes.push_back(std::move(item));
    }

    root["scenes"] = std::move(scenes);

    nlohmann::ordered_json musics = nlohmann::ordered_json::array();

    for (const music_track &music : map_data.musics) {
        nlohmann::ordered_json item;
        item["id"] = music.id;
        item["name"] = music.name;
        item["rel"] = music.rel;
        item["gain"] = music.gain;
        item["global"] = music.global;
        musics.push_back(std::move(item));
    }

    root["musics"] = std::move(musics);

    const std::string path =
        engine::platform::file::join(map_dir(map_data), "map.json");

    engine::platform::file::write_text(path, root.dump(4));
}

bool store::map_delete(std::size_t index) {
    if (index >= impl_->maps.size()) {
        return false;
    }

    engine::platform::file::remove_tree(map_dir(impl_->maps[index]));
    impl_->maps.erase(impl_->maps.begin() + static_cast<long>(index));
    return true;
}

bool store::character_name_taken(std::string_view name,
                                 std::string_view except_id) const {
    return name_taken(impl_->characters, name, except_id);
}

bool store::map_name_taken(std::string_view name,
                           std::string_view except_id) const {
    return name_taken(impl_->maps, name, except_id);
}

script_document &store::script_create() {
    std::vector<const char *> ids;
    ids.reserve(impl_->scripts.size() + 1);

    for (const script_document &script_data : impl_->scripts) {
        ids.push_back(script_data.id.c_str());
    }

    std::string id;
    next_id(id, "script", ids);

    script_document &created = impl_->scripts.emplace_back();
    created.id = id;
    created.name = std::string(engine::i18n::tr(engine::i18n::key::scriptNew));
    return created;
}

void store::script_save(const script_document &script_data) {
    nlohmann::ordered_json root;
    root["id"] = script_data.id;
    root["name"] = script_data.name;
    root["map_id"] = script_data.map_id;

    nlohmann::ordered_json scenes = nlohmann::ordered_json::array();

    for (const script_scene_entry &entry : script_data.scenes) {
        nlohmann::ordered_json item;
        item["name"] = entry.name;
        item["map_scene"] = entry.map_scene;

        nlohmann::ordered_json lines = nlohmann::ordered_json::array();

        for (const script_line &line : entry.lines) {
            nlohmann::ordered_json line_item;
            line_item["text"] = line.text;
            line_item["speaker"] = line.speaker;
            line_item["spoken_text"] = line.spoken_text;
            line_item["voice"] = line.voice;
            line_item["voice_ready"] = line.voice_ready;
            line_item["music_id"] = line.music_id;

            nlohmann::ordered_json actors = nlohmann::ordered_json::array();

            for (const script_actor &actor : line.actors) {
                nlohmann::ordered_json actor_item;
                actor_item["character_id"] = actor.character_id;
                actor_item["expression"] = actor.expression;
                actor_item["position"] = actor.position;
                actors.push_back(std::move(actor_item));
            }

            line_item["actors"] = std::move(actors);
            lines.push_back(std::move(line_item));
        }

        item["lines"] = std::move(lines);
        scenes.push_back(std::move(item));
    }

    root["scenes"] = std::move(scenes);

    const std::string directory = script_dir(script_data);
    engine::platform::file::make_dir(directory);

    const std::string path =
        engine::platform::file::join(directory, "script.json");

    engine::platform::file::write_text(path, root.dump(4));
}

bool store::script_delete(std::size_t index) {
    if (index >= impl_->scripts.size()) {
        return false;
    }

    engine::platform::file::remove_tree(script_dir(impl_->scripts[index]));
    impl_->scripts.erase(impl_->scripts.begin() + static_cast<long>(index));
    return true;
}

std::string store::path(const std::string &relative) const {
    return engine::platform::file::join(impl_->user_dir, relative);
}

std::string store::character_dir(const character &character_data) const {
    return path("characters/" + character_data.id);
}

std::string store::map_dir(const map &map_data) const {
    return path("maps/" + map_data.id);
}

std::string store::script_dir(const script_document &script_data) const {
    return path("scripts/" + script_data.id);
}

bool map::scene_is_adjacent(std::size_t scene_index,
                            std::size_t other_index) const {
    if (scene_index >= scenes.size()) {
        return false;
    }

    return scenes[scene_index].is_adjacent(other_index);
}

void map::scene_add_adjacent(std::size_t scene_index, std::size_t other_index) {
    if (scene_index >= scenes.size() || other_index >= scenes.size() ||
        scene_index == other_index) {
        return;
    }

    if (scene_is_adjacent(scene_index, other_index)) {
        return;
    }

    scenes[scene_index].add_adjacent(other_index);
    scenes[other_index].add_adjacent(scene_index);
}

void map::scene_remove_adjacent(std::size_t scene_index,
                                std::size_t other_index) {
    if (scene_index >= scenes.size()) {
        return;
    }

    scenes[scene_index].remove_adjacent(other_index);

    if (other_index < scenes.size()) {
        scenes[other_index].remove_adjacent(scene_index);
    }
}

void map::scene_move_adjacent(std::size_t scene_index, std::size_t from,
                              std::size_t to) {
    if (scene_index >= scenes.size()) {
        return;
    }

    scenes[scene_index].move_adjacent(from, to);
}

bool expression_delete(store &owner, character &target, std::size_t index) {
    if (index >= target.expressions.size()) {
        return false;
    }

    const std::string &sprite = target.expressions[index].sprite;

    if (!sprite.empty()) {
        bool referenced = false;

        for (std::size_t other = 0; other < target.expressions.size();
             ++other) {
            if (other != index && target.expressions[other].sprite == sprite) {
                referenced = true;
                break;
            }
        }

        if (!referenced) {
            engine::platform::file::remove(owner.path(sprite));
        }
    }

    target.expression_remove(index);
    return true;
}

} // namespace mano::game::data
