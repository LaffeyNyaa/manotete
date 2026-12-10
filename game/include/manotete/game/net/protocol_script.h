#pragma once

#include <cstdint>

#include "manotete/game/net/protocol_core.h"

namespace manotete::game::net {

/** One actor the host staged for the running script line: the sprite file it
    resolved from the host's own libraries, the position (0 center, 1 left, 2
    right) and whether the sprite is a humanoid bust. The client maps `sprite`
    to the file its content cache already holds, so staging a line never needs
    the script or its bound map on the client. */
struct message_script_actor {
    char sprite[rel_capacity];
    std::uint32_t position;
    std::uint8_t humanoid;
    std::uint8_t padding[3];
};

static_assert(sizeof(message_script_actor) == 520);

/** Starts or ends a script playback on every client, and repeats the running
    state to a late joiner so it hides its controls and joins the story at
    once. `name` is the playing script's display name. */
struct message_script_state {
    std::uint8_t active;
    std::uint8_t padding[3];
    std::uint32_t total_lines;
    char name[name_capacity];
};

static_assert(sizeof(message_script_state) == 72);

/** One staged line: everything a client draws without reading the script or its
    bound map, because the host resolved the background and sprite files and the
    voice. `utterance` is the room voice queued for the line, zero when it has
    none. `scene` and `music` are reserved and stay zero: the line's audio is
    placed by the voice chunks, which every listener re-scenes to its own
    position, and its music switches ride the GlobalMusic broadcast. */
struct message_script_line {
    std::uint32_t line;
    std::uint32_t total_lines;
    std::uint32_t utterance;
    std::uint32_t music;
    std::uint32_t actor_count;
    std::int32_t scene;
    std::uint8_t voiced;
    std::uint8_t preset_voiced;
    std::uint8_t padding[2];
    char background[rel_capacity];
    char text[chat_capacity];
    char name[name_capacity];
    std::uint8_t color[3];
    std::uint8_t padding2[1];
    message_script_actor actors[max_script_actors];
};

static_assert(sizeof(message_script_line) == 2680);

} // namespace manotete::game::net
