#ifndef MANOTETE_GAME_NET_PROTOCOL_SCRIPT_H
#define MANOTETE_GAME_NET_PROTOCOL_SCRIPT_H

#include <array>
#include <cstdint>

#include "manotete/game/net/protocol_core.h"

namespace manotete::game::net {
/** One actor the host staged for the running script line: the sprite file it
    resolved from the host's own libraries, the position (0 center, 1 left, 2
    right) and whether that sprite is a humanoid bust, which the host takes from
    the staged expression's own framing. The client maps `sprite` to the file
   its content cache already holds, so staging a line never needs the script or
   its bound map on the client. */
struct message_script_actor {
    std::array<char, rel_capacity> sprite{};
    std::uint32_t position = 0;
    std::uint8_t humanoid = 0;
    std::array<std::uint8_t, 3> padding{};
};

static_assert(sizeof(message_script_actor) == 520);

/** Starts or ends a script playback on every client, and repeats the running
    state to a late joiner so it hides its controls and joins the story at
    once. `name` is the playing script's display name. */
struct message_script_state {
    std::uint8_t active = 0;
    std::array<std::uint8_t, 3> padding{};
    std::uint32_t total_lines = 0;
    std::array<char, name_capacity> name{};
};

static_assert(sizeof(message_script_state) == 72);

/** One staged line: everything a client draws without reading the script or its
    bound map, because the host resolved the background and sprite files and the
    voice. `utterance` is the room voice queued for the line, zero when it has
    none. `scene` and `music` are reserved and stay zero: the line's audio is
    placed by the voice chunks, which every listener re-scenes to its own
    position, and its music switches ride the GlobalMusic broadcast. */
struct message_script_line {
    std::uint32_t line = 0;
    std::uint32_t total_lines = 0;
    std::uint32_t utterance = 0;
    std::uint32_t music = 0;
    std::uint32_t actor_count = 0;
    std::int32_t scene = 0;
    std::uint8_t voiced = 0;
    std::uint8_t preset_voiced = 0;
    std::array<std::uint8_t, 2> padding{};
    std::array<char, rel_capacity> background{};
    std::array<char, chat_capacity> text{};
    std::array<char, name_capacity> name{};
    std::array<std::uint8_t, 3> color{};
    std::array<std::uint8_t, 1> padding2{};
    std::array<message_script_actor, max_script_actors> actors{};
};

static_assert(sizeof(message_script_line) == 2680);
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_PROTOCOL_SCRIPT_H
