#ifndef MANO_GAME_RECORDING_REPLAY_STATE_H
#define MANO_GAME_RECORDING_REPLAY_STATE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/media/clip.h"
#include "manotete/game/play/room_types.h"
#include "manotete/game/recording/event_types.h"
#include "manotete/game/recording/replay_state_types.h"

/// Releases every text, list and event of `source` and resets it; NULL is a
/// no-op.
void mano_replay_source_destroy(mano_replay_source_t *source);

/// Reads the map, the character definitions and the journal of one recording
/// directory. Returns true and an owned localized error in `*error` on failure.
bool mano_replay_state_load(mano_replay_source_t *out, const char *directory,
                            size_t directory_size, char **error);

/// An older journal stored no utterance on a chat event, so each chat is paired
/// with the same speaker's earliest unclaimed voice event that starts at or
/// after it.
void mano_replay_state_pair_legacy_voice_utterances(
    const mano_recording_event_t *events, size_t count);

/// Attaches the recorded character data to every player that does not carry it
/// yet.
void mano_replay_state_attach_characters(
    mano_play_room_t *target, const mano_play_character_t *characters,
    size_t character_count);

/// Applies one journal event to a room exactly as live playback does.
void mano_replay_state_apply_event(mano_play_room_t *target,
                                   const mano_recording_event_t *value,
                                   const mano_replay_source_t *source,
                                   mano_replay_cursor_t *cursor);

/// Replays every event at or before `time_ms`, continuing where `cursor` left
/// off.
void mano_replay_state_apply_events_up_to(const mano_play_room_t *target,
                                          const mano_replay_source_t *source,
                                          uint64_t time_ms,
                                          mano_replay_cursor_t *cursor);

/// The observer room every derivation starts from: map loaded, no player, the
/// spawn scene as the listener scene, and `history_revision_seed` as the
/// revision its first history mutation takes.
void mano_replay_state_base_room(mano_play_room_t *target,
                                 const mano_replay_source_t *source,
                                 uint64_t history_revision_seed);

/// The room a recording shows at `position` with the given camera scene, music
/// index included. Stale notices are dropped because a jump must not replay
/// them.
void mano_replay_state_derive_room(mano_play_room_t *target,
                                   const mano_replay_source_t *source,
                                   bool has_camera_scene, int camera_scene,
                                   bool voice_synthesis,
                                   const mano_replay_position_t *position,
                                   mano_replay_cursor_t *cursor);

/// The last music ordinal recorded at or before `time_ms`.
uint32_t mano_replay_state_music_index_at(const mano_replay_source_t *source,
                                          uint64_t time_ms);

/// Indices of the voice events spanning `time_ms`: started at or before it and
/// still running. The caller frees the returned array.
size_t *mano_replay_state_voices_at(const mano_recording_event_t *events,
                                    size_t count, uint64_t time_ms,
                                    size_t *out_count);

/// The journal time a seek lands on, clamped to the recording.
uint64_t mano_replay_state_seek_time_ms(const mano_seek_target_t *target);

/// `clip` without everything before `from_ms`, so a seek into the middle of an
/// utterance starts it at the right sample. Returns NULL when nothing remains.
mano_clip_t *mano_replay_state_trim_voice(const mano_clip_t *clip,
                                          uint64_t from_ms);

#endif // MANO_GAME_RECORDING_REPLAY_STATE_H
