#include "manotete/game/recording/event.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <string>
#include <string_view>
#include <utility>

#include <nlohmann/json.hpp>

#include "manotete/game/recording/json_fields.h"

namespace manotete::game::recording {

namespace {

using json = nlohmann::ordered_json;
namespace fields = json_fields;

constexpr const char *kind_room = "room";
constexpr const char *kind_chat = "chat";
constexpr const char *kind_voice = "voice";
constexpr const char *kind_voice_status = "voiceStatus";
constexpr const char *kind_music = "music";
constexpr const char *kind_unknown = "unknown";

json player_to_json(const net::message_player &player) {
    json item;
    item["id"] = player.id;
    item["resource_owner"] = player.resource_owner;
    item["stand"] = player.stand;
    item["expression"] = player.expression;
    item["scene"] = player.scene;
    item["ping"] = player.ping;
    item["in_game"] = static_cast<int>(player.in_game);
    item["joined"] = static_cast<int>(player.joined);
    item["synced"] = static_cast<int>(player.synced);

    item["nickname"] =
        std::string(net::wire_text(player.nickname, net::name_capacity));

    item["character_id"] =
        std::string(net::wire_text(player.character_id, net::id_capacity));

    item["character_name"] =
        std::string(net::wire_text(player.character_name, net::name_capacity));

    item["color"] = json::array({static_cast<int>(player.color[0]),
                                 static_cast<int>(player.color[1]),
                                 static_cast<int>(player.color[2])});

    item["virtual_role"] = static_cast<int>(player.virtual_role);
    item["observer"] = static_cast<int>(player.observer);
    item["bot"] = static_cast<int>(player.bot);
    return item;
}

bool player_from_json(const json &value, net::message_player &out) {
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

    /** A recording written before the join flag existed only ever listed
        players that were in the game, so such an entry infers the flag from
        `in_game` instead of dropping everyone out of every player list. */
    const auto legacy_member =
        static_cast<std::uint8_t>(player.in_game != 0 ? 1 : 0);

    player.joined = fields::byte_or(value, "joined", legacy_member);
    player.synced = fields::byte_or(value, "synced");

    net::wire_copy(player.nickname, net::name_capacity,
                   fields::text_or(value, "nickname"));

    net::wire_copy(player.character_id, net::id_capacity,
                   fields::text_or(value, "character_id"));

    net::wire_copy(player.character_name, net::name_capacity,
                   fields::text_or(value, "character_name"));

    if (const auto color = value.find("color");
        color != value.end() && color->is_array()) {
        for (std::size_t channel = 0; channel < 3 && channel < color->size();
             ++channel) {
            player.color[channel] = fields::byte_value((*color)[channel]);
        }
    }

    player.virtual_role = fields::byte_or(value, "virtual_role");
    player.observer = fields::byte_or(value, "observer");
    player.bot = fields::byte_or(value, "bot");

    out = player;
    return true;
}

json room_to_json(const room_event &value) {
    const net::message_room_state &state = value.state;

    json root;

    root["room_name"] =
        std::string(net::wire_text(state.room_name, net::name_capacity));

    root["map_id"] =
        std::string(net::wire_text(state.map_id, net::id_capacity));

    root["map_name"] =
        std::string(net::wire_text(state.map_name, net::name_capacity));

    root["capacity"] = state.capacity;
    root["count"] = state.count;
    root["voice_synthesis"] = state.voice_synthesis != 0;
    root["voice_translation"] = state.voice_translation != 0;

    const std::size_t count = static_cast<std::size_t>(std::min<std::uint64_t>(
        state.count, static_cast<std::uint64_t>(net::max_players)));

    json players = json::array();

    for (std::size_t index = 0; index < count; ++index) {
        players.push_back(player_to_json(state.players[index]));
    }

    root["players"] = std::move(players);
    root["voice_online"] = state.voice_online != 0;
    root["mt_online"] = state.mt_online != 0;
    root["voice_fish"] = state.voice_fish != 0;
    root["voice_tone"] = state.voice_tone != 0;
    return root;
}

bool room_from_json(const json &root, room_event &out) {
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

    net::wire_copy(state.room_name, net::name_capacity,
                   fields::text_or(root, "room_name"));

    net::wire_copy(state.map_id, net::id_capacity,
                   fields::text_or(root, "map_id"));

    net::wire_copy(state.map_name, net::name_capacity,
                   fields::text_or(root, "map_name"));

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

    /** The delivery capability joined the room state with the tone feature, so
        a journal written before it simply never had one. */
    const bool tone_recorded = fields::has_boolean(root, "voice_tone") &&
                               fields::boolean_or(root, "voice_tone");

    state.voice_tone = tone_recorded ? 1 : 0;

    const std::size_t encoded = std::min(array->size(), players);

    for (std::size_t index = 0; index < encoded; ++index) {
        if (!player_from_json((*array)[index], state.players[index])) {
            return false;
        }
    }

    out = std::move(result);
    return true;
}

bool chat_from_json(const json &root, chat_event &out) {
    if (!fields::has_integer(root, "speaker") ||
        !fields::has_integer(root, "scene") ||
        !fields::has_string(root, "text")) {
        return false;
    }

    chat_event result;
    result.speaker = fields::uint32_or(root, "speaker");
    result.scene = fields::int32_or(root, "scene", -1);
    result.utterance = fields::uint32_or(root, "utterance");
    result.preset_voiced = fields::boolean_or(root, "preset_voiced");
    result.text = fields::text_or(root, "text");
    out = std::move(result);
    return true;
}

bool voice_from_json(const json &root, voice_event &out) {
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
    result.scene = fields::int32_or(root, "scene", -1);
    result.utterance = fields::uint32_or(root, "utterance");
    result.start_ms = fields::unsigned_or(root, "start_ms");
    result.duration_ms = fields::unsigned_or(root, "duration_ms");
    result.file = fields::text_or(root, "file");
    out = std::move(result);
    return true;
}

bool voice_status_from_json(const json &root, voice_status_event &out) {
    if (!fields::has_integer(root, "speaker") ||
        !fields::has_integer(root, "scene") ||
        !fields::has_integer(root, "phase")) {
        return false;
    }

    voice_status_event result;
    result.speaker = fields::uint32_or(root, "speaker");
    result.scene = fields::int32_or(root, "scene", -1);
    result.phase = fields::uint32_or(root, "phase");
    out = result;
    return true;
}

} // namespace

std::string encode_event(const event &value) {
    json root;
    root["t"] = value.time_ms;

    switch (value.kind) {
    case event_kind::Room: {
        root["k"] = kind_room;
        root.update(room_to_json(value.room));
        break;
    }

    case event_kind::Chat: {
        root["k"] = kind_chat;
        root["speaker"] = value.chat.speaker;
        root["scene"] = value.chat.scene;
        root["utterance"] = value.chat.utterance;
        root["preset_voiced"] = value.chat.preset_voiced;
        root["text"] = value.chat.text;
        break;
    }

    case event_kind::Voice: {
        root["k"] = kind_voice;
        root["speaker"] = value.voice.speaker;
        root["scene"] = value.voice.scene;
        root["utterance"] = value.voice.utterance;
        root["start_ms"] = value.voice.start_ms;
        root["duration_ms"] = value.voice.duration_ms;
        root["file"] = value.voice.file;
        break;
    }

    case event_kind::VoiceStatus: {
        root["k"] = kind_voice_status;
        root["speaker"] = value.status.speaker;
        root["scene"] = value.status.scene;
        root["phase"] = value.status.phase;
        break;
    }

    case event_kind::Music: {
        root["k"] = kind_music;
        root["index"] = value.music.index;
        break;
    }

    case event_kind::Unknown: {
        root["k"] = kind_unknown;
        break;
    }
    }

    return root.dump() + "\n";
}

bool decode_event(std::string_view line, event &out) {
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

        if (kind == kind_room) {
            if (!room_from_json(root, result.room)) {
                return false;
            }

            result.kind = event_kind::Room;
        } else if (kind == kind_chat) {
            if (!chat_from_json(root, result.chat)) {
                return false;
            }

            result.kind = event_kind::Chat;
        } else if (kind == kind_voice) {
            if (!voice_from_json(root, result.voice)) {
                return false;
            }

            result.kind = event_kind::Voice;
        } else if (kind == kind_voice_status) {
            if (!voice_status_from_json(root, result.status)) {
                return false;
            }

            result.kind = event_kind::VoiceStatus;
        } else if (kind == kind_music) {
            if (!fields::has_integer(root, "index")) {
                return false;
            }

            result.music.index =
                fields::uint32_or(root, "index", net::no_music_index);

            result.kind = event_kind::Music;
        } else {
            result.kind = event_kind::Unknown;
        }

        out = std::move(result);
        return true;
    } catch (const std::exception &) {
        return false;
    }
}

} // namespace manotete::game::recording
