#ifndef MANOTETE_GAME_PLAY_PRESENTATION_H
#define MANOTETE_GAME_PLAY_PRESENTATION_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/game/play/room.h"

namespace manotete::game::play {
/// The name an utterance is attributed to: the loaded character name when it
/// is available, the wire character name otherwise.
std::string player_name(const player &speaker);

/// The color an utterance is attributed to.
std::array<std::uint8_t, 3> player_color(const player &speaker);

/// Queues one already-formatted notice, keeping the queue bounded.
void push_notice(room &target, std::string text);

/// Whether a voice source in `source_scene` reaches a listener in
/// `listener_scene`; sounds in the listener's own scene always do. An absent
/// side means the place is unknown, which is just as audible.
bool audible(const room &target, std::optional<std::int32_t> source_scene,
             std::optional<std::int32_t> listener_scene);

/// Queues one presence notice from a localized key, naming the member's
/// character when `character` is set and its nickname otherwise, so a member
/// that has not picked a role still gets a named notice.
void presence_notice(room &target, const net::message_player &info,
                     std::string_view key, bool character);

/// Queues the name-and-text notice of an utterance heard from another scene.
/// Both views are read only while the notice text is formatted, so the caller's
/// own strings outlive the call.
void speech_notice(room &target, std::string_view name, std::string_view text);

/// The two member lists a room snapshot differs across: who stood in the room
/// before, and who stands in it now. A struct so a caller cannot feed the new
/// list to the old and back.
struct room_member_lists {
    std::span<const player> previous;
    std::span<const player> updated;
};

/// Emits presence notices for the difference between two room snapshots.
/// Observers are invisible to everyone and raise no notice.
void emit_room_notices(room &target, const room_member_lists &members,
                       std::optional<std::int32_t> local_scene);

/// Applies a room snapshot, preserving each kept player's loaded character and
/// sprite animation. Returns the players the snapshot dropped, so the network
/// session can release the character resources they owned. `playing` enables
/// presence notices.
std::vector<player> apply_room_state(room &target,
                                     const net::message_room_state &state,
                                     bool playing);

/// Appends an incoming utterance to the dialog, history and standing group. An
/// observer only perceives what reaches its listener. `utterance` is the id the
/// room queued for its voice, or zero when the utterance was never
/// synthesized. `preset_voiced` marks a voice that came from a character
/// preset, which carries no AI-generated annotation.
void handle_chat(room &target, std::uint32_t speaker, std::string_view text,
                 std::uint32_t utterance = 0, bool preset_voiced = false);

/// Appends a map-wide broadcast to the dialog and history of every scene. A
/// broadcast has no speaker, so it shows as bare text everywhere and changes
/// neither the standing group nor any voice.
void handle_broadcast(room &target, std::string_view text);

/// Starts or ends a script playback: while it runs every control hides and the
/// staged line replaces the players on the stage. Ending it leaves the dialog
/// and history untouched but drops the voice status, because the playback owns
/// it and its Clear note may never arrive.
void apply_script_state(room &target, bool active, std::string_view name,
                        std::uint32_t total_lines);

/// Stages one line of the running script: its cast and background replace the
/// players on the stage, and its text enters the dialog and the history the way
/// an utterance does, without touching the standing group.
void apply_script_line(room &target, const script_line &line);

/// Appends the lines a unique role kept for its new player.
void restore_history(room &target, const net::message_history_line *lines,
                     std::size_t count);

/// Recomputes the standing group, its sprite targets and positions.
void update_sprite_targets(room &target);

/// Advances every player's fade and critically damped sprite motion.
void update_animations(room &target, float delta);
} // namespace manotete::game::play

#endif // MANOTETE_GAME_PLAY_PRESENTATION_H
