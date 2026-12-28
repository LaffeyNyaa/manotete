#include "manotete/game/recording/event.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <string>
#include <string_view>
#include <utility>

#include <nlohmann/json.hpp>

#include "manotete/game/net/wire_writer.h"
#include "manotete/game/recording/json_fields.h"

namespace manotete::game::recording {
namespace {
using json = nlohmann::ordered_json;
using fields = json_fields;

class event_codec {
  public:
    static std::string encode(const event &value);
    static bool decode(std::string_view line, event &out);

  private:
    struct entry {
        std::string_view name;
        event_kind kind;
        bool (*decode_fn)(const json &root, event &out);
        void (*encode_fn)(const event &value, json &root);
    };

    static constexpr std::string_view kind_room = "room";
    static constexpr std::string_view kind_chat = "chat";
    static constexpr std::string_view kind_voice = "voice";
    static constexpr std::string_view kind_voice_status = "voiceStatus";
    static constexpr std::string_view kind_music = "music";
    static constexpr std::string_view kind_script_state = "scriptState";
    static constexpr std::string_view kind_script_line = "scriptLine";
    static constexpr std::string_view kind_item = "item";
    static constexpr std::string_view kind_unknown = "unknown";

    static json player_to_json(const net::message_player &player);
    static bool player_from_json(const json &value, net::message_player &out);
    static json room_to_json(const room_event &value);
    static bool room_from_json(const json &root, room_event &out);
    static bool chat_from_json(const json &root, chat_event &out);
    static bool voice_from_json(const json &root, voice_event &out);

    static bool voice_status_from_json(const json &root,
                                       voice_status_event &out);

    static bool decode_room(const json &root, event &out);
    static bool decode_chat(const json &root, event &out);
    static bool decode_voice(const json &root, event &out);
    static bool decode_voice_status(const json &root, event &out);
    static bool decode_music(const json &root, event &out);

    static bool script_state_from_json(const json &root,
                                       script_state_event &out);

    static bool script_actor_from_json(const json &value,
                                       script_actor_event &out);

    static bool script_line_from_json(const json &root, script_line_event &out);
    static bool item_from_json(const json &root, net::message_item_event &out);
    static bool decode_script_state(const json &root, event &out);
    static bool decode_script_line(const json &root, event &out);
    static bool decode_item(const json &root, event &out);
    static bool decode_unknown([[maybe_unused]] const json &root, event &out);
    static void encode_room(const event &value, json &root);
    static void encode_chat(const event &value, json &root);
    static void encode_voice(const event &value, json &root);
    static void encode_voice_status(const event &value, json &root);
    static void encode_music(const event &value, json &root);
    static void encode_script_state(const event &value, json &root);
    static json script_actor_to_json(const script_actor_event &actor);
    static void encode_script_line(const event &value, json &root);
    static void encode_item(const event &value, json &root);

    static void encode_unknown([[maybe_unused]] const event &value,
                               [[maybe_unused]] json &root);

    static constexpr std::array<entry, 9> codecs_{
        {
            {
                .name = kind_room,
                .kind = event_kind::Room,
                .decode_fn = &event_codec::decode_room,
                .encode_fn = &event_codec::encode_room,
            },
            {
                .name = kind_chat,
                .kind = event_kind::Chat,
                .decode_fn = &event_codec::decode_chat,
                .encode_fn = &event_codec::encode_chat,
            },
            {
                .name = kind_voice,
                .kind = event_kind::Voice,
                .decode_fn = &event_codec::decode_voice,
                .encode_fn = &event_codec::encode_voice,
            },
            {
                .name = kind_voice_status,
                .kind = event_kind::VoiceStatus,
                .decode_fn = &event_codec::decode_voice_status,
                .encode_fn = &event_codec::encode_voice_status,
            },
            {
                .name = kind_music,
                .kind = event_kind::Music,
                .decode_fn = &event_codec::decode_music,
                .encode_fn = &event_codec::encode_music,
            },
            {
                .name = kind_script_state,
                .kind = event_kind::ScriptState,
                .decode_fn = &event_codec::decode_script_state,
                .encode_fn = &event_codec::encode_script_state,
            },
            {
                .name = kind_script_line,
                .kind = event_kind::ScriptLine,
                .decode_fn = &event_codec::decode_script_line,
                .encode_fn = &event_codec::encode_script_line,
            },
            {
                .name = kind_item,
                .kind = event_kind::Item,
                .decode_fn = &event_codec::decode_item,
                .encode_fn = &event_codec::encode_item,
            },
            {
                .name = kind_unknown,
                .kind = event_kind::Unknown,
                .decode_fn = &event_codec::decode_unknown,
                .encode_fn = &event_codec::encode_unknown,
            },
        },
    };
};

json event_codec::player_to_json(const net::message_player &player) {
    json item;
    item.update({{"id", player.id}});
    item.update({{"resource_owner", player.resource_owner}});
    item.update({{"stand", player.stand}});
    item.update({{"expression", player.expression}});
    item.update({{"scene", player.scene}});
    item.update({{"ping", player.ping}});
    item.update({{"in_game", static_cast<int>(player.in_game)}});
    item.update({{"joined", static_cast<int>(player.joined)}});
    item.update({{"synced", static_cast<int>(player.synced)}});

    item.update({{"nickname", std::string(net::wire_text(player.nickname))}});

    item.update(
        {{"character_id", std::string(net::wire_text(player.character_id))}});

    const std::string character_name =
        std::string(net::wire_text(player.character_name));

    item.update({{"character_name", character_name}});

    const json color = json::array({
        static_cast<int>(player.color.at(0)),
        static_cast<int>(player.color.at(1)),
        static_cast<int>(player.color.at(2)),
    });

    item.update({{"color", color}});

    item.update({{"virtual_role", static_cast<int>(player.virtual_role)}});
    item.update({{"observer", static_cast<int>(player.observer)}});
    item.update({{"bot", static_cast<int>(player.bot)}});
    return item;
}

bool event_codec::player_from_json(const json &value,
                                   net::message_player &out) {
    if (!value.is_object()) {
        return false;
    }

    net::message_player player{};
    player.id = fields::uint32_or(value, "id");
    player.resource_owner = fields::uint32_or(value, "resource_owner");
    player.stand = fields::uint32_or(value, "stand");
    player.expression = fields::uint32_or(value, "expression");
    player.scene = fields::int32_or(value, "scene");
    player.ping = fields::uint16_or(value, "ping");
    player.in_game = fields::byte_or(value, "in_game");

    // A recording written before the join flag existed only ever listed
    // players that were in the game, so such an entry infers the flag from
    // `in_game` instead of dropping everyone out of every player list.
    const auto legacy_member =
        static_cast<std::uint8_t>(player.in_game != 0 ? 1 : 0);

    player.joined = fields::byte_or(value, "joined", legacy_member);
    player.synced = fields::byte_or(value, "synced");

    net::wire_writer{player.nickname}.copy(fields::text_or(value, "nickname"));

    net::wire_writer{player.character_id}.copy(
        fields::text_or(value, "character_id"));

    net::wire_writer{player.character_name}.copy(
        fields::text_or(value, "character_name"));

    if (const auto color = value.find("color");
        color != value.end() && color->is_array()) {
        for (std::size_t channel = 0; channel < 3 && channel < color->size();
             ++channel) {
            player.color.at(channel) = fields::byte_value((*color).at(channel));
        }
    }

    player.virtual_role = fields::byte_or(value, "virtual_role");
    player.observer = fields::byte_or(value, "observer");
    player.bot = fields::byte_or(value, "bot");

    out = player;
    return true;
}

json event_codec::room_to_json(const room_event &value) {
    const net::message_room_state &state = value.state;

    json root;

    root.update({{"room_name", std::string(net::wire_text(state.room_name))}});

    root.update({{"map_id", std::string(net::wire_text(state.map_id))}});

    root.update({{"map_name", std::string(net::wire_text(state.map_name))}});

    root.update({{"capacity", state.capacity}});
    root.update({{"count", state.count}});
    root.update({{"voice_synthesis", state.voice_synthesis != 0}});
    root.update({{"voice_translation", state.voice_translation != 0}});

    const std::size_t count = static_cast<std::size_t>(std::min<std::uint64_t>(
        state.count, static_cast<std::uint64_t>(net::max_players)));

    json players = json::array();

    for (std::size_t index = 0; index < count; ++index) {
        players.push_back(player_to_json(state.players.at(index)));
    }

    root.update({{"players", std::move(players)}});
    root.update({{"voice_online", state.voice_online != 0}});
    root.update({{"mt_online", state.mt_online != 0}});
    root.update({{"voice_fish", state.voice_fish != 0}});
    root.update({{"voice_tone", state.voice_tone != 0}});
    return root;
}

bool event_codec::room_from_json(const json &root, room_event &out) {
    if (!fields::has_string(root, "room_name") ||
        !fields::has_string(root, "map_id") ||
        !fields::has_string(root, "map_name") ||
        !fields::has_integer(root, "capacity") ||
        !fields::has_integer(root, "count") ||
        !fields::has_boolean(root, "voice_synthesis") ||
        !fields::has_boolean(root, "voice_translation") ||
        !fields::has_boolean(root, "voice_online") ||
        !fields::has_boolean(root, "mt_online")) {
        return false;
    }

    const auto array = root.find("players");

    if (array == root.end() || !array->is_array()) {
        return false;
    }

    room_event result;
    net::message_room_state &state = result.state;

    net::wire_writer{state.room_name}.copy(fields::text_or(root, "room_name"));

    net::wire_writer{state.map_id}.copy(fields::text_or(root, "map_id"));

    net::wire_writer{state.map_name}.copy(fields::text_or(root, "map_name"));

    state.capacity = fields::uint32_or(root, "capacity");

    const std::uint64_t count = fields::unsigned_or(root, "count");

    const std::size_t players =
        static_cast<std::size_t>(std::min<std::uint64_t>(
            count, static_cast<std::uint64_t>(net::max_players)));

    state.count = static_cast<std::uint32_t>(players);
    state.voice_synthesis = fields::boolean_or(root, "voice_synthesis") ? 1 : 0;

    state.voice_translation =
        fields::boolean_or(root, "voice_translation") ? 1 : 0;

    state.voice_online = fields::boolean_or(root, "voice_online") ? 1 : 0;
    state.mt_online = fields::boolean_or(root, "mt_online") ? 1 : 0;
    state.voice_fish = fields::boolean_or(root, "voice_fish") ? 1 : 0;

    // The delivery capability joined the room state with the tone feature, so
    // a journal written before it simply never had one.
    const bool tone_recorded = fields::has_boolean(root, "voice_tone") &&
                               fields::boolean_or(root, "voice_tone");

    state.voice_tone = tone_recorded ? 1 : 0;

    const std::size_t encoded = std::min(array->size(), players);

    for (std::size_t index = 0; index < encoded; ++index) {
        if (!player_from_json((*array).at(index), state.players.at(index))) {
            return false;
        }
    }

    // room_event is trivially copyable, so a move here would memcpy anyway.
    out = result;
    return true;
}

bool event_codec::chat_from_json(const json &root, chat_event &out) {
    if (!fields::has_integer(root, "speaker") ||
        !fields::has_integer(root, "scene") ||
        !fields::has_string(root, "text")) {
        return false;
    }

    chat_event result;
    result.speaker = fields::uint32_or(root, "speaker");

    // -1 is the journal contract value for "no scene".
    const std::int32_t stored_chat_scene =
        fields::int32_or(root, "scene", no_scene_journal_value);

    if (stored_chat_scene >= 0) {
        result.scene = stored_chat_scene;
    }

    result.utterance = fields::uint32_or(root, "utterance");
    result.preset_voiced = fields::boolean_or(root, "preset_voiced");
    result.text = fields::text_or(root, "text");
    out = std::move(result);
    return true;
}

bool event_codec::voice_from_json(const json &root, voice_event &out) {
    if (!fields::has_integer(root, "speaker") ||
        !fields::has_integer(root, "scene") ||
        !fields::has_integer(root, "utterance") ||
        !fields::has_integer(root, "start_ms") ||
        !fields::has_integer(root, "duration_ms") ||
        !fields::has_string(root, "file")) {
        return false;
    }

    voice_event result;
    result.speaker = fields::uint32_or(root, "speaker");

    // -1 is the journal contract value for "no scene".
    const std::int32_t stored_voice_scene =
        fields::int32_or(root, "scene", no_scene_journal_value);

    if (stored_voice_scene >= 0) {
        result.scene = stored_voice_scene;
    }

    result.utterance = fields::uint32_or(root, "utterance");
    result.start_ms = fields::unsigned_or(root, "start_ms");
    result.duration_ms = fields::unsigned_or(root, "duration_ms");
    result.file = fields::text_or(root, "file");
    out = std::move(result);
    return true;
}

bool event_codec::voice_status_from_json(const json &root,
                                         voice_status_event &out) {
    if (!fields::has_integer(root, "speaker") ||
        !fields::has_integer(root, "scene") ||
        !fields::has_integer(root, "phase")) {
        return false;
    }

    voice_status_event result;
    result.speaker = fields::uint32_or(root, "speaker");

    // -1 is the journal contract value for "no scene".
    const std::int32_t stored_status_scene =
        fields::int32_or(root, "scene", no_scene_journal_value);

    if (stored_status_scene >= 0) {
        result.scene = stored_status_scene;
    }

    result.phase = fields::uint32_or(root, "phase");
    out = result;
    return true;
}

bool event_codec::decode_room(const json &root, event &out) {
    if (!room_from_json(root, out.room)) {
        return false;
    }

    out.kind = event_kind::Room;
    return true;
}

bool event_codec::decode_chat(const json &root, event &out) {
    if (!chat_from_json(root, out.chat)) {
        return false;
    }

    out.kind = event_kind::Chat;
    return true;
}

bool event_codec::decode_voice(const json &root, event &out) {
    if (!voice_from_json(root, out.voice)) {
        return false;
    }

    out.kind = event_kind::Voice;
    return true;
}

bool event_codec::decode_voice_status(const json &root, event &out) {
    if (!voice_status_from_json(root, out.status)) {
        return false;
    }

    out.kind = event_kind::VoiceStatus;
    return true;
}

bool event_codec::decode_music(const json &root, event &out) {
    if (!fields::has_integer(root, "index")) {
        return false;
    }

    out.music.index = fields::uint32_or(root, "index", net::no_music_index);
    out.kind = event_kind::Music;
    return true;
}

bool event_codec::script_state_from_json(const json &root,
                                         script_state_event &out) {
    if (!fields::has_boolean(root, "active") ||
        !fields::has_string(root, "name") ||
        !fields::has_integer(root, "total_lines")) {
        return false;
    }

    script_state_event result;
    result.active = fields::boolean_or(root, "active");
    result.name = fields::text_or(root, "name");
    result.total_lines = fields::uint32_or(root, "total_lines");
    out = std::move(result);
    return true;
}

bool event_codec::script_actor_from_json(const json &value,
                                         script_actor_event &out) {
    if (!value.is_object() || !fields::has_string(value, "sprite") ||
        !fields::has_integer(value, "position")) {
        return false;
    }

    script_actor_event result;
    result.sprite = fields::text_or(value, "sprite");
    result.position = fields::uint32_or(value, "position");
    result.humanoid = fields::boolean_or(value, "humanoid", true);
    out = std::move(result);
    return true;
}

bool event_codec::script_line_from_json(const json &root,
                                        script_line_event &out) {
    if (!fields::has_integer(root, "line") ||
        !fields::has_integer(root, "total_lines") ||
        !fields::has_integer(root, "utterance") ||
        !fields::has_string(root, "background") ||
        !fields::has_string(root, "name") ||
        !fields::has_string(root, "text")) {
        return false;
    }

    script_line_event result;
    result.line = fields::uint32_or(root, "line");
    result.total_lines = fields::uint32_or(root, "total_lines");
    result.utterance = fields::uint32_or(root, "utterance");
    result.voiced = fields::boolean_or(root, "voiced");
    result.preset_voiced = fields::boolean_or(root, "preset_voiced");
    result.echo = fields::boolean_or(root, "echo");
    result.background = fields::text_or(root, "background");
    result.name = fields::text_or(root, "name");
    result.text = fields::text_or(root, "text");

    if (const auto color = root.find("color");
        color != root.end() && color->is_array()) {
        for (std::size_t channel = 0; channel < 3 && channel < color->size();
             ++channel) {
            result.color.at(channel) = fields::byte_value((*color).at(channel));
        }
    }

    const auto actors = root.find("actors");

    if (actors != root.end() && actors->is_array()) {
        const std::size_t count =
            std::min(actors->size(), net::max_script_actors);

        for (std::size_t index = 0; index < count; ++index) {
            script_actor_event actor;

            if (!script_actor_from_json((*actors).at(index), actor)) {
                return false;
            }

            result.actors.push_back(std::move(actor));
        }
    }

    out = std::move(result);
    return true;
}

bool event_codec::item_from_json(const json &root,
                                 net::message_item_event &out) {
    if (!fields::has_integer(root, "actor") ||
        !fields::has_integer(root, "item") ||
        !fields::has_integer(root, "target") ||
        !fields::has_integer(root, "scene") ||
        !fields::has_integer(root, "image_size") ||
        !fields::has_integer(root, "kind") ||
        !fields::has_integer(root, "view") ||
        !fields::has_boolean(root, "found") ||
        !fields::has_boolean(root, "has_image") ||
        !fields::has_string(root, "item_name") ||
        !fields::has_string(root, "item_description") ||
        !fields::has_string(root, "actor_name") ||
        !fields::has_string(root, "target_name")) {
        return false;
    }

    net::message_item_event result{};
    result.actor = fields::uint32_or(root, "actor");
    result.item = fields::uint32_or(root, "item");
    result.target = fields::uint32_or(root, "target");
    result.scene = fields::int32_or(root, "scene");
    result.image_size = fields::uint32_or(root, "image_size");
    result.kind = fields::byte_or(root, "kind");
    result.view = fields::byte_or(root, "view");
    result.found = fields::boolean_or(root, "found") ? 1 : 0;
    result.has_image = fields::boolean_or(root, "has_image") ? 1 : 0;

    net::wire_writer{result.item_name}.copy(fields::text_or(root, "item_name"));

    net::wire_writer{result.item_description}.copy(
        fields::text_or(root, "item_description"));

    net::wire_writer{result.actor_name}.copy(
        fields::text_or(root, "actor_name"));

    net::wire_writer{result.target_name}.copy(
        fields::text_or(root, "target_name"));

    net::wire_writer{result.actor_nickname}.copy(
        fields::text_or(root, "actor_nickname"));

    if (const auto hash = root.find("image_hash");
        hash != root.end() && hash->is_array()) {
        for (std::size_t index = 0;
             index < result.image_hash.size() && index < hash->size();
             ++index) {
            result.image_hash.at(index) = fields::byte_value((*hash).at(index));
        }
    }

    out = result;
    return true;
}

bool event_codec::decode_script_state(const json &root, event &out) {
    if (!script_state_from_json(root, out.script_state)) {
        return false;
    }

    out.kind = event_kind::ScriptState;
    return true;
}

bool event_codec::decode_script_line(const json &root, event &out) {
    if (!script_line_from_json(root, out.script_line)) {
        return false;
    }

    out.kind = event_kind::ScriptLine;
    return true;
}

bool event_codec::decode_item(const json &root, event &out) {
    if (!item_from_json(root, out.item)) {
        return false;
    }

    out.kind = event_kind::Item;
    return true;
}

bool event_codec::decode_unknown([[maybe_unused]] const json &root,
                                 event &out) {
    out.kind = event_kind::Unknown;
    return true;
}

void event_codec::encode_room(const event &value, json &root) {
    root.update(room_to_json(value.room));
}

void event_codec::encode_chat(const event &value, json &root) {
    root.update({{"speaker", value.chat.speaker}});

    // -1 is the journal contract value for "no scene".
    root.update({{"scene", value.chat.scene.value_or(no_scene_journal_value)}});

    root.update({{"utterance", value.chat.utterance}});
    root.update({{"preset_voiced", value.chat.preset_voiced}});
    root.update({{"text", value.chat.text}});
}

void event_codec::encode_voice(const event &value, json &root) {
    root.update({{"speaker", value.voice.speaker}});

    // -1 is the journal contract value for "no scene".
    root.update(
        {{"scene", value.voice.scene.value_or(no_scene_journal_value)}});

    root.update({{"utterance", value.voice.utterance}});
    root.update({{"start_ms", value.voice.start_ms}});
    root.update({{"duration_ms", value.voice.duration_ms}});
    root.update({{"file", value.voice.file}});
}

void event_codec::encode_voice_status(const event &value, json &root) {
    root.update({{"speaker", value.status.speaker}});

    // -1 is the journal contract value for "no scene".
    root.update(
        {{"scene", value.status.scene.value_or(no_scene_journal_value)}});

    root.update({{"phase", value.status.phase}});
}

void event_codec::encode_music(const event &value, json &root) {
    root.update({{"index", value.music.index}});
}

void event_codec::encode_script_state(const event &value, json &root) {
    root.update({{"active", value.script_state.active}});
    root.update({{"name", value.script_state.name}});
    root.update({{"total_lines", value.script_state.total_lines}});
}

json event_codec::script_actor_to_json(const script_actor_event &actor) {
    json item;
    item.update({{"sprite", actor.sprite}});
    item.update({{"position", actor.position}});
    item.update({{"humanoid", actor.humanoid}});
    return item;
}

void event_codec::encode_script_line(const event &value, json &root) {
    const script_line_event &line = value.script_line;

    root.update({{"line", line.line}});
    root.update({{"total_lines", line.total_lines}});
    root.update({{"utterance", line.utterance}});
    root.update({{"voiced", line.voiced}});
    root.update({{"preset_voiced", line.preset_voiced}});
    root.update({{"echo", line.echo}});
    root.update({{"background", line.background}});
    root.update({{"name", line.name}});
    root.update({{"text", line.text}});

    const json color = json::array({
        static_cast<int>(line.color.at(0)),
        static_cast<int>(line.color.at(1)),
        static_cast<int>(line.color.at(2)),
    });

    root.update({{"color", color}});

    json actors = json::array();

    for (const script_actor_event &actor : line.actors) {
        actors.push_back(script_actor_to_json(actor));
    }

    root.update({{"actors", std::move(actors)}});
}

void event_codec::encode_item(const event &value, json &root) {
    const net::message_item_event &item = value.item;

    root.update({{"actor", item.actor}});
    root.update({{"item", item.item}});
    root.update({{"target", item.target}});
    root.update({{"scene", item.scene}});
    root.update({{"image_size", item.image_size}});
    root.update({{"kind", static_cast<int>(item.kind)}});
    root.update({{"view", static_cast<int>(item.view)}});
    root.update({{"found", item.found != 0}});
    root.update({{"has_image", item.has_image != 0}});
    root.update({{"item_name", std::string(net::wire_text(item.item_name))}});

    const std::string item_description =
        std::string(net::wire_text(item.item_description));

    root.update({{"item_description", item_description}});

    root.update({{"actor_name", std::string(net::wire_text(item.actor_name))}});

    root.update(
        {{"actor_nickname", std::string(net::wire_text(item.actor_nickname))}});

    root.update(
        {{"target_name", std::string(net::wire_text(item.target_name))}});

    if (item.has_image != 0) {
        json hash = json::array();

        for (const std::uint8_t byte : item.image_hash) {
            hash.push_back(static_cast<int>(byte));
        }

        root.update({{"image_hash", std::move(hash)}});
    }
}

void event_codec::encode_unknown([[maybe_unused]] const event &value,
                                 [[maybe_unused]] json &root) {}

std::string event_codec::encode(const event &value) {
    json root;
    root.update({{"t", value.time_ms}});

    // The ranges algorithm returns a class iterator here, so the
    // qualified-auto suggestion does not compile.
    // NOLINTNEXTLINE(readability-qualified-auto)
    const auto found = std::ranges::find(codecs_, value.kind, &entry::kind);

    if (found != codecs_.end()) {
        root.update({{"k", std::string(found->name)}});
        found->encode_fn(value, root);
    }

    return root.dump() + "\n";
}

bool event_codec::decode(std::string_view line, event &out) {
    try {
        const json root = json::parse(line.begin(), line.end(), nullptr, false);

        if (root.is_discarded() || !root.is_object()) {
            return false;
        }

        if (!fields::has_integer(root, "t") || !fields::has_string(root, "k")) {
            return false;
        }

        event result;
        result.time_ms = fields::unsigned_or(root, "t");

        const std::string kind = fields::text_or(root, "k");
        const std::string_view key{kind};

        // The ranges algorithm returns a class iterator here, so the
        // qualified-auto suggestion does not compile.
        // NOLINTNEXTLINE(readability-qualified-auto)
        const auto found = std::ranges::find(codecs_, key, &entry::name);

        if (found == codecs_.end()) {
            result.kind = event_kind::Unknown;
        } else if (!found->decode_fn(root, result)) {
            return false;
        }

        out = std::move(result);
        return true;
    } catch (const std::exception &) {
        return false;
    }
}
} // namespace

std::string encode_event(const event &value) {
    return event_codec::encode(value);
}

bool event::decode(std::string_view line, event &out) {
    return event_codec::decode(line, out);
}
} // namespace manotete::game::recording
