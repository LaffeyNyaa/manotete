#ifndef MANO_GAME_PLAY_ROOM_H
#define MANO_GAME_PLAY_ROOM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/game/item/item_types.h"
#include "manotete/game/play/room_types.h"

/// Initializes an empty room. Release its owned text and lists with
/// `mano_play_room_destroy`.
void mano_play_room_init(mano_play_room_t *room);

/// Releases every text and list owned by `room`; NULL is a no-op.
void mano_play_room_destroy(mano_play_room_t *room);

/// Whether `member` counts as a member of the room: a peer becomes one by
/// entering character selection, while a room-owned unplayed role never does.
bool mano_play_listed(const mano_play_player_t *member);

/// Whether one presence takes part in standing at all.
bool mano_play_standing_counts(const mano_message_player_t *presence);

/// The standing group one presence belongs to: its stand pointer when it
/// points at another member, or its own id when it anchors or stands alone.
uint32_t mano_play_standing_anchor(const mano_message_player_t *presence);

/// How many presences in `room` stand with `anchor` in `scene`.
size_t mano_play_standing_group_size(const mano_message_player_t *room,
                                     size_t room_count, uint32_t anchor,
                                     int32_t scene);

/// The anchor `moving` adopts to stand with `target`, or zero when the join is
/// refused. A group holds presences of one scene only and is capped by `limit`.
uint32_t mano_play_standing_join_anchor(const mano_message_player_t *room,
                                        size_t room_count,
                                        const mano_message_player_t *moving,
                                        const mano_message_player_t *target,
                                        size_t limit);

/// The id the companions of `departing` adopt once it leaves, or zero when its
/// departure scatters nobody.
uint32_t
mano_play_standing_leave_anchor(const mano_message_player_t *room,
                                size_t room_count,
                                const mano_message_player_t *departing);

/// The group pointer a remaining member carries once `adopt` takes over the
/// group its anchor left: the new anchor for a follower, and cleared for the
/// member that anchors the group itself.
uint32_t mano_play_standing_adopted(const mano_message_player_t *companion,
                                    uint32_t adopt);

/// @return The member with `id`, or NULL when absent. Borrowed.
mano_play_player_t *mano_play_room_player_by_id(mano_play_room_t *room,
                                                uint32_t id);

/// @return The member with `id`, or NULL when absent. Borrowed.
const mano_play_player_t *
mano_play_room_player_by_id_const(const mano_play_room_t *room, uint32_t id);

/// @return The local player, or NULL for an observer or an unknown self id.
mano_play_player_t *mano_play_room_self(mano_play_room_t *room);

/// @return The local player, or NULL for an observer or an unknown self id.
const mano_play_player_t *
mano_play_room_self_const(const mano_play_room_t *room);

/// @return The scene the local listener is in, setting `has_scene`, or false
/// when it stands in no scene.
bool mano_play_room_current_scene(const mano_play_room_t *room,
                                  int32_t *out_scene);

/// @return How many real people the room holds, whether playing, watching or
/// still choosing.
uint32_t mano_play_room_people_count(const mano_play_room_t *room);

/// Resolves a scene image, empty for an invalid scene. The result is borrowed
/// from the room's own map.
mano_text_result_t mano_play_room_scene_image(const mano_play_room_t *room,
                                              bool has_scene, int scene_index);

/// @return The standing group a member belongs to.
uint32_t mano_play_room_group_key(const mano_play_player_t *member);

/// @return True when two members belong to the same standing group.
bool mano_play_room_same_group(const mano_play_player_t *first,
                               const mano_play_player_t *second);

/// @return How many members of `room` belong to the group `key`.
size_t mano_play_room_group_size(const mano_play_room_t *room, uint32_t key);

/// @return Milliseconds left on the local scene's speech cooldown at `now_ms`.
uint32_t mano_play_room_cooldown_remaining(const mano_play_room_t *room,
                                           uint64_t now_ms);

/// Pushes one already-localized notice, keeping at most
/// `MANO_PLAY_NOTICE_QUEUE_LIMIT`.
void mano_play_room_push_notice(mano_play_room_t *room, const char *text,
                                size_t text_size);

/// Formats and pushes a presence notice using `key` as the locale template.
void mano_play_room_presence_notice(mano_play_room_t *room,
                                    const mano_message_player_t *info,
                                    const char *key, size_t key_size,
                                    bool character);

/// Formats and pushes a cross-scene speech notice.
void mano_play_room_speech_notice(mano_play_room_t *room, const char *name,
                                  size_t name_size, const char *text,
                                  size_t text_size);

/// Compares the previous and updated member lists and pushes the notices the
/// differences earned.
void mano_play_room_emit_room_notices(
    mano_play_room_t *room, const mano_play_room_member_lists_t *members,
    bool has_local_scene, int32_t local_scene);

/// Applies one wire room state, carrying over runtime animation state and
/// emitting presence notices when `playing`.
/// @param out_removed Receives the players that disappeared, which the caller
/// releases with `mano_play_player_list_destroy`.
mano_status_t mano_play_room_apply_room_state(
    mano_play_room_t *room, const mano_message_room_state_t *state,
    bool playing, mano_play_player_list_t *out_removed);

/// Releases the players and owned strings of a player list.
void mano_play_player_list_destroy(mano_play_player_list_t *players);

/// Handles one incoming chat utterance, sanitizing it once at the room entry
/// before it reaches the dialog, history, notices or a recording.
mano_status_t mano_play_room_handle_chat(mano_play_room_t *room,
                                         uint32_t speaker, const char *text,
                                         size_t text_size, uint32_t utterance,
                                         bool preset_voiced);

/// Shows a speakerless system line in the dialog and the history.
mano_status_t mano_play_room_handle_broadcast(mano_play_room_t *room,
                                              const char *text,
                                              size_t text_size);

/// Shows a speakerless system line without merging into the previous line.
mano_status_t mano_play_room_push_system_line(mano_play_room_t *room,
                                              const char *text,
                                              size_t text_size);

/// Replaces the committed item list the room draws.
mano_status_t
mano_play_room_apply_item_list(mano_play_room_t *room,
                               const mano_item_definition_t *items,
                               size_t item_count);

/// Drops one item the server deleted from the room's list.
void mano_play_room_apply_item_delete(mano_play_room_t *room, uint32_t id);

/// Turns one authoritative item action outcome into a speakerless system line
/// and, for a Show or received Give, the temporary item card.
mano_status_t
mano_play_room_handle_item_event(mano_play_room_t *room,
                                 const mano_item_action_event_t *event);

/// @return How far through its lifetime the current item card is, in [0, 1].
float mano_play_room_item_show_progress(const mano_play_room_t *room,
                                        uint64_t now_ms);

/// @return The indices of the room's items `player_id` holds, which the caller
/// frees with `free`.
mano_status_t mano_play_room_held_items(const mano_play_room_t *room,
                                        uint32_t player_id,
                                        const char *player_uuid,
                                        size_t player_uuid_size,
                                        mano_item_index_list_t *out);

/// Updates the running script's active flag, name and total line count.
mano_status_t mano_play_room_apply_script_state(mano_play_room_t *room,
                                                bool active, const char *name,
                                                size_t name_size,
                                                uint32_t total_lines);

/// Stages one script line, writing its text into the dialog and the history.
mano_status_t
mano_play_room_apply_script_line(mano_play_room_t *room,
                                 const mano_play_script_line_t *line);

/// Restores a run of history lines from the server.
mano_status_t
mano_play_room_restore_history(mano_play_room_t *room,
                               const mano_message_history_line_t *lines,
                               size_t count);

/// Recomputes which standing sprites are visible and where they slide.
void mano_play_room_update_sprite_targets(mano_play_room_t *room);

/// Advances sprite fades, slides and expression cross-fades by `delta` seconds.
void mano_play_room_update_animations(mano_play_room_t *room, float delta);

/// Appends one utterance to the history, merging it into the last line when
/// the speaker and voice flags match.
mano_status_t mano_play_room_append_history(mano_play_room_t *room,
                                            const mano_play_player_t *speaker,
                                            const char *text, size_t text_size,
                                            bool distant, uint32_t utterance,
                                            bool preset_voiced);

#endif // MANO_GAME_PLAY_ROOM_H
