#include "mano/game/recording/event.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <limits>
#include <string>
#include <string_view>
#include <utility>

#include <nlohmann/json.hpp>

namespace mano::game::recording {

namespace {

using json = nlohmann::ordered_json;

constexpr const char *kind_room = "room";
constexpr const char *kind_chat = "chat";
constexpr const char *kind_voice = "voice";
constexpr const char *kind_voice_status = "voiceStatus";
constexpr const char *kind_music = "music";
constexpr const char *kind_unknown = "unknown";

std::uint64_t unsigned_value(const json &value) {
    if (!value.is_number_integer()) {
        return 0;
    }

    if (value.is_number_unsigned()) {
        return value.get<std::uint64_t>();
    }

    const std::int64_t number = value.get<std::int64_t>();
    return number < 0 ? 0 : static_cast<std::uint64_t>(number);
}

std::uint64_t unsigned_field(const json &object, const char *key,
                             std::uint64_t fallback = 0) {
    const auto value = object.find(key);
    return value == object.end() ? fallback : unsigned_value(*value);
}

std::int64_t signed_field(const json &object, const char *key,
                          std::int64_t fallback = 0) {
    const auto value = object.find(key);

    if (value == object.end() || !value->is_number_integer()) {
        return fallback;
    }

    if (value->is_number_unsigned()) {
        const std::uint64_t number = value->get<std::uint64_t>();

        const auto maximum = static_cast<std::uint64_t>(
            std::numeric_limits<std::int64_t>::max());

        return static_cast<std::int64_t>(std::min(number, maximum));
    }

    return value->get<std::int64_t>();
}

std::uint32_t uint32_field(const json &object, const char *key,
                           std::uint32_t fallback = 0) {
    const std::uint64_t number = unsigned_field(object, key, fallback);

    const auto maximum =
        static_cast<std::uint64_t>(std::numeric_limits<std::uint32_t>::max());

    return static_cast<std::uint32_t>(std::min(number, maximum));
}

std::int32_t int32_field(const json &object, const char *key,
                         std::int32_t fallback = 0) {
    const std::int64_t number =
        signed_field(object, key, static_cast<std::int64_t>(fallback));

    const auto minimum =
        static_cast<std::int64_t>(std::numeric_limits<std::int32_t>::min());

    const auto maximum =
        static_cast<std::int64_t>(std::numeric_limits<std::int32_t>::max());

    return static_cast<std::int32_t>(std::clamp(number, minimum, maximum));
}

std::uint16_t uint16_field(const json &object, const char *key,
                           std::uint16_t fallback = 0) {
    const std::uint64_t number = unsigned_field(object, key, fallback);

    const auto maximum =
        static_cast<std::uint64_t>(std::numeric_limits<std::uint16_t>::max());

    return static_cast<std::uint16_t>(std::min(number, maximum));
}

std::uint8_t byte_value(const json &value, std::uint8_t fallback = 0) {
    if (!value.is_number_integer()) {
        return fallback;
    }

    return static_cast<std::uint8_t>(
        std::min<std::uint64_t>(unsigned_value(value), 255));
}

std::uint8_t byte_field(const json &object, const char *key,
                        std::uint8_t fallback = 0) {
    const auto value = object.find(key);
    return value == object.end() ? fallback : byte_value(*value, fallback);
}

std::string string_field(const json &object, const char *key) {
    const auto value = object.find(key);

    if (value == object.end() || !value->is_string()) {
        return {};
    }

    return value->get<std::string>();
}

bool bool_value(const json &value, bool fallback) {
    if (value.is_boolean()) {
        return value.get<bool>();
    }

    if (value.is_number_integer()) {
        return unsigned_value(value) != 0;
    }

    return fallback;
}

bool bool_field(const json &object, const char *key, bool fallback = false) {
    const auto value = object.find(key);
    return value == object.end() ? fallback : bool_value(*value, fallback);
}

bool has_integer(const json &object, const char *key) {
    const auto value = object.find(key);
    return value != object.end() && value->is_number_integer();
}

bool has_string(const json &object, const char *key) {
    const auto value = object.find(key);
    return value != object.end() && value->is_string();
}

bool has_boolean(const json &object, const char *key) {
    const auto value = object.find(key);

    return value != object.end() &&
           (value->is_boolean() || value->is_number_integer());
}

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
    player.id = uint32_field(value, "id");
    player.resource_owner = uint32_field(value, "resource_owner");
    player.stand = uint32_field(value, "stand");
    player.expression = uint32_field(value, "expression");
    player.scene = int32_field(value, "scene");
    player.ping = uint16_field(value, "ping");
    player.in_game = byte_field(value, "in_game");

    /** A recording written before the join flag existed only ever listed
        players that were in the game, so such an entry infers the flag from
        `in_game` instead of dropping everyone out of every player list. */
    const auto legacy_member =
        static_cast<std::uint8_t>(player.in_game != 0 ? 1 : 0);

    player.joined = byte_field(value, "joined", legacy_member);
    player.synced = byte_field(value, "synced");

    net::wire_copy(player.nickname, net::name_capacity,
                   string_field(value, "nickname"));

    net::wire_copy(player.character_id, net::id_capacity,
                   string_field(value, "character_id"));

    net::wire_copy(player.character_name, net::name_capacity,
                   string_field(value, "character_name"));

    if (const auto color = value.find("color");
        color != value.end() && color->is_array()) {
        for (std::size_t channel = 0; channel < 3 && channel < color->size();
             ++channel) {
            player.color[channel] = byte_value((*color)[channel]);
        }
    }

    player.virtual_role = byte_field(value, "virtual_role");
    player.observer = byte_field(value, "observer");
    player.bot = byte_field(value, "bot");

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
    if (!has_string(root, "room_name") || !has_string(root, "map_id") ||
        !has_string(root, "map_name") || !has_integer(root, "capacity") ||
        !has_integer(root, "count") || !has_boolean(root, "voice_synthesis") ||
        !has_boolean(root, "voice_translation") ||
        !has_boolean(root, "voice_online") || !has_boolean(root, "mt_online")) {
        return false;
    }

    const auto array = root.find("players");

    if (array == root.end() || !array->is_array()) {
        return false;
    }

    room_event result;
    net::message_room_state &state = result.state;

    net::wire_copy(state.room_name, net::name_capacity,
                   string_field(root, "room_name"));

    net::wire_copy(state.map_id, net::id_capacity,
                   string_field(root, "map_id"));

    net::wire_copy(state.map_name, net::name_capacity,
                   string_field(root, "map_name"));

    state.capacity = uint32_field(root, "capacity");

    const std::uint64_t count = unsigned_field(root, "count");

    const std::size_t players =
        static_cast<std::size_t>(std::min<std::uint64_t>(
            count, static_cast<std::uint64_t>(net::max_players)));

    state.count = static_cast<std::uint32_t>(players);
    state.voice_synthesis = bool_field(root, "voice_synthesis") ? 1 : 0;
    state.voice_translation = bool_field(root, "voice_translation") ? 1 : 0;
    state.voice_online = bool_field(root, "voice_online") ? 1 : 0;
    state.mt_online = bool_field(root, "mt_online") ? 1 : 0;
    state.voice_fish = bool_field(root, "voice_fish") ? 1 : 0;

    /** The delivery capability joined the room state with the tone feature, so
        a journal written before it simply never had one. */
    const bool tone_recorded =
        has_boolean(root, "voice_tone") && bool_field(root, "voice_tone");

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
    if (!has_integer(root, "speaker") || !has_integer(root, "scene") ||
        !has_string(root, "text")) {
        return false;
    }

    chat_event result;
    result.speaker = uint32_field(root, "speaker");
    result.scene = int32_field(root, "scene", -1);
    result.utterance = uint32_field(root, "utterance");
    result.preset_voiced = bool_field(root, "preset_voiced");
    result.text = string_field(root, "text");
    out = std::move(result);
    return true;
}

bool voice_from_json(const json &root, voice_event &out) {
    if (!has_integer(root, "speaker") || !has_integer(root, "scene") ||
        !has_integer(root, "utterance") || !has_integer(root, "start_ms") ||
        !has_integer(root, "duration_ms") || !has_string(root, "file")) {
        return false;
    }

    voice_event result;
    result.speaker = uint32_field(root, "speaker");
    result.scene = int32_field(root, "scene", -1);
    result.utterance = uint32_field(root, "utterance");
    result.start_ms = unsigned_field(root, "start_ms");
    result.duration_ms = unsigned_field(root, "duration_ms");
    result.file = string_field(root, "file");
    out = std::move(result);
    return true;
}

bool voice_status_from_json(const json &root, voice_status_event &out) {
    if (!has_integer(root, "speaker") || !has_integer(root, "scene") ||
        !has_integer(root, "phase")) {
        return false;
    }

    voice_status_event result;
    result.speaker = uint32_field(root, "speaker");
    result.scene = int32_field(root, "scene", -1);
    result.phase = uint32_field(root, "phase");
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

        if (!has_integer(root, "t") || !has_string(root, "k")) {
            return false;
        }

        event result;
        result.time_ms = unsigned_field(root, "t");

        const std::string kind = string_field(root, "k");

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
            if (!has_integer(root, "index")) {
                return false;
            }

            result.music.index =
                uint32_field(root, "index", net::no_music_index);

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

} // namespace mano::game::recording
