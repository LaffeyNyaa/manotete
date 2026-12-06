#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "mano/game/play/room.h"

namespace mano::game::play {

/** The name an utterance is attributed to: the loaded character name when it
    is available, the wire character name otherwise. */
std::string player_name(const player &speaker);

/** The color an utterance is attributed to. */
std::array<std::uint8_t, 3> player_color(const player &speaker);

/** Queues one already-formatted notice, keeping the queue bounded. */
void push_notice(room &target, std::string text);

/** Whether a voice source in `source_scene` reaches a listener in
    `listener_scene`; sounds in the listener's own scene always do. */
bool audible(const room &target, std::int32_t source_scene,
             std::int32_t listener_scene);

/** Queues one presence notice from a localized key, naming the member's
    character when `character` is set and its nickname otherwise, so a member
    that has not picked a role still gets a named notice. */
void presence_notice(room &target, const net::message_player &info,
                     std::string_view key, bool character);

/** Queues the name-and-text notice of an utterance heard from another scene. */
void speech_notice(room &target, const std::string &name,
                   const std::string &text);

/** Emits presence notices for the difference between two room snapshots.
    Observers are invisible to everyone and raise no notice. */
void emit_room_notices(room &target, const std::vector<player> &previous,
                       const std::vector<player> &updated,
                       std::int32_t local_scene);

/** Applies a room snapshot, preserving each kept player's loaded character and
    sprite animation. Returns the players the snapshot dropped, so the network
    session can release the character resources they owned. `playing` enables
    presence notices. */
std::vector<player> apply_room_state(room &target,
                                     const net::message_room_state &state,
                                     bool playing);

/** Whether `room` would synthesize a voice for this character's utterance:
    the room's enabled speech stage must find a usable source on the speaker,
    which is an imported sample except for Fish, whose reference id suffices. */
bool utterance_voiced(const room &target, const character &speaker);

/** Appends an incoming utterance to the dialog, history and standing group. An
    observer only perceives what reaches its listener. */
void handle_chat(room &target, std::uint32_t speaker, std::string_view text);

/** Appends a map-wide broadcast to the dialog and history of every scene. A
    broadcast has no speaker, so it shows as bare text everywhere and changes
    neither the standing group nor any voice. */
void handle_broadcast(room &target, std::string_view text);

/** Appends the lines a unique role kept for its new player. */
void restore_history(room &target, const net::message_history_line *lines,
                     std::size_t count);

/** Recomputes the standing group, its sprite targets and positions. */
void update_sprite_targets(room &target);

/** Advances every player's fade and critically damped sprite motion. */
void update_animations(room &target, float delta);

} // namespace mano::game::play
