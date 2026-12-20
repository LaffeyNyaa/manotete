#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <exception>
#include <iterator>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include <SDL3/SDL.h>
#include <nlohmann/json.hpp>

#include "manotete/engine/core/bytes.h"
#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/net/character_json.h"
#include "manotete/game/net/resource_manifest.h"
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
                          engine::core::const_byte_span hash,
                          std::string_view rel, std::string_view path,
                          resource_kind kind, std::uint32_t owner) {
    const std::string key(rel);
    const auto recorded = session_data.owned_rel_rows.find(key);

    const auto rel_hit = [&path, &kind, &owner, &hash, &session_data](
                             std::size_t index, owned_resource &owned) {
        // A file offered again after its contents changed has to be served
        // under its new digest, or the upload request that arrives for the
        // new hash finds nothing here and the room waits forever.
        if (!hash_equals(std::as_bytes(std::span(owned.hash)), hash)) {
            hash_store(hash, owned.hash);
            owned.path.assign(path);

            session_data.owned_hash_rows.insert_or_assign(digest_key(hash),
                                                          index);
        }

        owned.kind = static_cast<std::uint8_t>(kind);
        owned.owner = owner;

        return &owned;
    };

    if (recorded != session_data.owned_rel_rows.end() &&
        recorded->second < session_data.owned.size()) {
        owned_resource &owned = session_data.owned.at(recorded->second);

        if (owned.rel == rel) {
            return rel_hit(recorded->second, owned);
        }
    }

    for (std::size_t index = 0; index < session_data.owned.size(); ++index) {
        owned_resource &owned = session_data.owned.at(index);

        if (owned.rel == rel) {
            session_data.owned_rel_rows.insert_or_assign(key, index);
            return rel_hit(index, owned);
        }
    }

    owned_resource owned;
    hash_store(hash, owned.hash);
    owned.rel.assign(rel);
    owned.path.assign(path);
    owned.kind = static_cast<std::uint8_t>(kind);
    owned.owner = owner;
    session_data.owned.push_back(std::move(owned));

    const std::size_t row = session_data.owned.size() - 1;
    session_data.owned_rel_rows.insert_or_assign(key, row);
    session_data.owned_hash_rows.emplace(digest_key(hash), row);

    return &session_data.owned.back();
}

const owned_resource *owned_find_hash(const session &session_data,
                                      engine::core::const_byte_span hash) {
    const std::string key = digest_key(hash);

    const auto recorded = session_data.owned_hash_rows.find(key);

    if (recorded != session_data.owned_hash_rows.end() &&
        recorded->second < session_data.owned.size()) {
        const owned_resource &owned = session_data.owned.at(recorded->second);

        if (hash_equals(std::as_bytes(std::span(owned.hash)), hash)) {
            return &owned;
        }
    }

    for (std::size_t index = 0; index < session_data.owned.size(); ++index) {
        const owned_resource &owned = session_data.owned.at(index);

        if (hash_equals(std::as_bytes(std::span(owned.hash)), hash)) {
            session_data.owned_hash_rows.emplace(key, index);
            return &owned;
        }
    }

    return nullptr;
}

const owned_resource *owned_find_rel(const session &session_data,
                                     std::string_view rel) {
    const std::string key(rel);

    const auto recorded = session_data.owned_rel_rows.find(key);

    if (recorded != session_data.owned_rel_rows.end() &&
        recorded->second < session_data.owned.size()) {
        const owned_resource &owned = session_data.owned.at(recorded->second);

        if (owned.rel == rel) {
            return &owned;
        }
    }

    for (std::size_t index = 0; index < session_data.owned.size(); ++index) {
        const owned_resource &owned = session_data.owned.at(index);

        if (owned.rel == rel) {
            session_data.owned_rel_rows.insert_or_assign(key, index);
            return &owned;
        }
    }

    return nullptr;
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
/// Reads one string member of a JSON object; reports whether the field was
/// there, so callers keep their own default when it is not.
bool json_string(const json &object, std::string_view key, std::string *out) {
    const auto found = object.find(key);

    if (found == object.end() || !found->is_string()) {
        return false;
    }

    *out = found->get<std::string>();
    return true;
}

bool json_int(const json &object, std::string_view key, int *out) {
    const auto found = object.find(key);

    if (found == object.end() || !found->is_number()) {
        return false;
    }

    *out = found->get<int>();
    return true;
}

bool json_double(const json &object, std::string_view key, double *out) {
    const auto found = object.find(key);

    if (found == object.end() || !found->is_number()) {
        return false;
    }

    *out = found->get<double>();
    return true;
}

bool json_bool(const json &object, std::string_view key, bool *out) {
    const auto found = object.find(key);

    if (found == object.end() || !found->is_boolean()) {
        return false;
    }

    *out = found->get<bool>();
    return true;
}

bool json_string(const json &object, std::string_view key,
                 std::optional<std::string> *out) {
    std::string value;

    if (!json_string(object, key, &value)) {
        return false;
    }

    *out = std::move(value);
    return true;
}

bool json_bool(const json &object, std::string_view key,
               std::optional<bool> *out) {
    bool value = false;

    if (!json_bool(object, key, &value)) {
        return false;
    }

    *out = value;
    return true;
}

/// One scene document: name, floor image, standing spot, echo flag, linked
/// music and the neighbours walking allows.
void load_map_scene(session &session_data, const json &item) {
    session_scene target;

    json_string(item, "name", &target.name);

    std::string image;

    if (json_string(item, "image", &image)) {
        target.image = resource_path(session_data, 0, image);
    }

    if (const auto position = item.find("position"); position != item.end() &&
                                                     position->is_array() &&
                                                     position->size() == 3) {
        for (std::size_t axis = 0; axis < 3; ++axis) {
            const json &value = (*position).at(axis);

            if (value.is_number()) {
                target.position.at(axis) =
                    static_cast<float>(value.get<double>());
            }
        }
    }

    double yaw = 0.0;

    if (json_double(item, "yaw", &yaw)) {
        target.yaw = static_cast<float>(yaw);
    }

    json_bool(item, "indoor_echo", &target.indoor_echo);

    if (const auto adjacent = item.find("adjacent");
        adjacent != item.end() && adjacent->is_array()) {
        for (const json &value : *adjacent) {
            if (value.is_number()) {
                target.adjacent.push_back(value.get<int>());
            }
        }
    }

    json_string(item, "music_id", &target.music_id);

    session_data.map.scenes.push_back(std::move(target));
}

void load_map_scenes(session &session_data, const json &root) {
    const auto scenes = root.find("scenes");

    if (scenes == root.end() || !scenes->is_array()) {
        return;
    }

    session_data.map.scenes.reserve(scenes->size());

    for (const json &item : *scenes) {
        if (item.is_object()) {
            load_map_scene(session_data, item);
        }
    }
}

/// One music document: only tracks carrying both an id and a path enter the
/// table, and the gain is clamped on read exactly as the editor clamps it.
void load_map_music(session &session_data, const json &item) {
    std::string id;
    std::string rel;

    if (!json_string(item, "id", &id) || id.empty() ||
        !json_string(item, "rel", &rel) || rel.empty()) {
        return;
    }

    session_music music;
    music.id = std::move(id);
    music.rel = rel;
    music.path = resource_path(session_data, 0, rel);

    json_string(item, "name", &music.name);

    double gain = 0.0;

    if (json_double(item, "gain", &gain)) {
        music.gain = static_cast<float>(SDL_clamp(gain, 0.0, 16.0));
    }

    json_bool(item, "global", &music.global);

    session_data.map.musics.push_back(std::move(music));
}

void load_map_musics(session &session_data, const json &root) {
    const auto musics = root.find("musics");

    if (musics == root.end() || !musics->is_array()) {
        return;
    }

    session_data.map.musics.reserve(musics->size());

    for (const json &item : *musics) {
        if (item.is_object()) {
            load_map_music(session_data, item);
        }
    }
}

/// Resolves tracks whose resource was not published when the map loaded. A
/// host and a joining client both load the map before every catalog entry has
/// arrived, so a one-shot resolution at load time leaves those tracks silent
/// forever; re-resolving only empty paths is cheap and leaves live tracks be.
void resolve_pending_music_paths(session &session_data) {
    for (session_music &music : session_data.map.musics) {
        if (music.path.empty() && !music.rel.empty()) {
            music.path = resource_path(session_data, 0, music.rel);
        }
    }
}

bool map_load(session &session_data) {
    if (session_data.map_loaded) {
        return true;
    }

    const std::string rel = map_json_rel(session_data.map_id);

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
    session_data.map.spawn_scene = std::nullopt;

    json_string(root, "name", &session_data.map.name);

    // -1 is the wire and old-save contract value for "no spawn scene".
    std::int32_t spawn_scene = data::no_spawn_scene_value;

    json_int(root, "spawn_scene", &spawn_scene);

    if (spawn_scene >= 0) {
        session_data.map.spawn_scene = spawn_scene;
    }

    std::string thumbnail;

    if (json_string(root, "thumbnail", &thumbnail)) {
        session_data.map.thumbnail = resource_path(session_data, 0, thumbnail);
    }

    if (session_data.map.thumbnail.empty()) {
        session_data.map.thumbnail = session_data.thumbnail_path;
    }

    load_map_scenes(session_data, root);
    load_map_musics(session_data, root);

    session_data.map_loaded = !session_data.map.scenes.empty();

    return session_data.map_loaded;
}

/// Overwrites only the color channels the document actually names.
void apply_parsed_color(const character_json &parsed,
                        session_character &character_data) {
    if (!parsed.color) {
        return;
    }

    for (std::size_t channel = 0; channel < 3; ++channel) {
        if (parsed.color->present.at(channel)) {
            character_data.color.at(channel) = parsed.color->value.at(channel);
        }
    }
}

/// Lays the parsed document over the wire identity: name, color, gender and
/// the sample voice, each only where the document carries it.
void apply_character_json(session &session_data, session_player &player,
                          const character_json &parsed) {
    session_character &character_data = player.character;
    character_data.id = wire_text(player.info.character_id);
    character_data.name = wire_text(player.info.character_name);
    character_data.color = player.info.color;
    character_data.gender = data::gender_kind::Other;
    character_data.loaded = true;

    if (parsed.name) {
        character_data.name = *parsed.name;
    }

    apply_parsed_color(parsed, character_data);

    if (parsed.gender) {
        character_data.gender = *parsed.gender;
    }

    if (parsed.humanoid) {
        character_data.humanoid = *parsed.humanoid;
    }

    if (parsed.speech_language) {
        character_data.speech_language = *parsed.speech_language;
    }

    if (parsed.fish_audio_voice) {
        character_data.fish_audio_voice = *parsed.fish_audio_voice;
    }

    if (parsed.voice && !parsed.voice->empty()) {
        character_data.voice_rel = *parsed.voice;

        character_data.voice = resource_path(
            session_data, player.info.resource_owner, character_data.voice_rel);
    }
}

/// Copies the presets over, stopping at the runtime cap the editor enforces.
void apply_parsed_presets(session &session_data, const session_player &player,
                          const character_json &parsed,
                          session_character &character_data) {
    for (const character_preset_json &source : parsed.presets) {
        if (character_data.presets.size() >= data::max_presets) {
            return;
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
}

/// Copies the expressions over and resolves each sprite against its provider's
/// catalog. An expression whose document names no framing predates the
/// per-expression flag and inherits the character-level one.
void apply_parsed_expressions(const session &session_data,
                              const session_player &player,
                              const character_json &parsed,
                              session_character &character_data) {
    character_data.expressions.reserve(parsed.expressions.size());

    std::ranges::transform(
        parsed.expressions, std::back_inserter(character_data.expressions),
        [&session_data, &player,
         &character_data](const character_expression_json &source) {
            session_expression target;

            target.name = source.name;
            target.rel = source.sprite;

            target.non_humanoid =
                source.non_humanoid.value_or(!character_data.humanoid);

            target.path = resource_path(session_data,
                                        player.info.resource_owner, target.rel);

            return target;
        });
}

bool character_load(session &session_data, session_player &player) {
    const std::string id{wire_text(player.info.character_id)};

    if (id.empty()) {
        return false;
    }

    if (player.character.loaded && player.character.id == id) {
        return true;
    }

    const std::string rel = character_json_rel(id);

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
    apply_character_json(session_data, player, *parsed);
    apply_parsed_presets(session_data, player, *parsed, player.character);
    apply_parsed_expressions(session_data, player, *parsed, player.character);

    player.character.terms = parsed->terms;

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

/// Keeps the channels the three-slot color array actually carries; a partial
/// array still counts as a color, the rest keeps the caller's default.
void parse_color_array(const json &color, character_json &parsed) {
    character_color_json parsed_color;

    for (std::size_t channel = 0; channel < 3; ++channel) {
        const json &value = color.at(channel);

        if (!value.is_number()) {
            continue;
        }

        parsed_color.value.at(channel) = static_cast<std::uint8_t>(
            SDL_clamp(static_cast<int>(value.get<double>()), 0, 255));

        parsed_color.present.at(channel) = true;
    }

    parsed.color = parsed_color;
}

void parse_character_expressions(const json &root, character_json &parsed) {
    const auto expressions = root.find("expressions");

    if (expressions == root.end() || !expressions->is_array()) {
        return;
    }

    for (const json &item : *expressions) {
        std::string name;
        std::string sprite;

        if (!item.is_object() || !json_string(item, "name", &name) ||
            !json_string(item, "sprite", &sprite)) {
            continue;
        }

        character_expression_json expression_data;
        expression_data.name = std::move(name);
        expression_data.sprite = std::move(sprite);
        json_bool(item, "non_humanoid", &expression_data.non_humanoid);
        parsed.expressions.push_back(std::move(expression_data));
    }
}

void parse_character_presets(const json &root, character_json &parsed) {
    const auto presets = root.find("presets");

    if (presets == root.end() || !presets->is_array()) {
        return;
    }

    for (const json &item : *presets) {
        std::string text;

        if (!item.is_object() || !json_string(item, "text", &text)) {
            continue;
        }

        character_preset_json preset;
        preset.text = std::move(text);

        json_string(item, "name", &preset.name);

        std::string voice;

        if (json_string(item, "voice", &voice) && !voice.empty()) {
            preset.voice = std::move(voice);
        }

        parsed.presets.push_back(std::move(preset));
    }
}

void parse_character_terms(const json &root, character_json &parsed) {
    const auto terms = root.find("terms");

    if (terms == root.end() || !terms->is_array()) {
        return;
    }

    for (const json &item : *terms) {
        std::string source;
        std::string target;

        if (!item.is_object() || !json_string(item, "source", &source) ||
            !json_string(item, "target", &target)) {
            continue;
        }

        data::term term_data;
        term_data.source = std::move(source);
        term_data.target = std::move(target);
        parsed.terms.push_back(std::move(term_data));
    }
}
} // namespace

std::optional<character_json> parse_character_json(std::string_view text) {
    const json root = json::parse(text.begin(), text.end(), nullptr, false);

    if (root.is_discarded() || !root.is_object()) {
        return std::nullopt;
    }

    character_json parsed;

    json_string(root, "name", &parsed.name);

    const auto color = root.find("color");

    if (color != root.end() && color->is_array() && color->size() == 3) {
        parse_color_array(*color, parsed);
    }

    int gender = 0;

    if (json_int(root, "gender", &gender)) {
        parsed.gender = static_cast<data::gender_kind>(SDL_clamp(gender, 0, 2));
    }

    json_bool(root, "humanoid", &parsed.humanoid);

    int language = 0;

    if (json_int(root, "tts_language", &language)) {
        parsed.speech_language = static_cast<data::tts_language>(SDL_clamp(
            language, 0, static_cast<int>(data::tts_language::Count) - 1));
    }

    json_string(root, "fish_audio_voice", &parsed.fish_audio_voice);
    json_string(root, "voice", &parsed.voice);
    json_string(root, "persona", &parsed.persona);

    parse_character_expressions(root, parsed);
    parse_character_presets(root, parsed);
    parse_character_terms(root, parsed);

    return parsed;
}

void refresh_runtime(session &session_data) {
    if (!session_data.map_loaded && map_load(session_data)) {
        preload_map(session_data);
    }

    resolve_pending_music_paths(session_data);

    for (session_player &player : session_data.players) {
        if (player.character.loaded &&
            player.character.id == wire_text(player.info.character_id)) {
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
            session_player &player = session_data.players.at(index);

            const std::string id{wire_text(player.info.character_id)};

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
