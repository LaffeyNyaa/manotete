#ifndef MANO_GAME_RECORDING_RECORDER_H
#define MANO_GAME_RECORDING_RECORDER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/game/core/game.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/session.h"
#include "manotete/game/play/room_types.h"

/// Records one finished game session into a self-contained directory under
/// the recordings root. The recorder copies every asset it needs, captures all
/// room broadcasts, text and voice, and flushes the journal from a worker
/// thread so a crash loses at most one flush interval.
typedef struct mano_recorder mano_recorder_t;

/// Creates the recording directory and writes the map, the character
/// definitions known at entry and the initial manifest.
mano_recorder_t *mano_recorder_create(mano_game_t *game,
                                      mano_session_t *session);

/// Saves everything and closes the recording; NULL is a no-op.
void mano_recorder_destroy(mano_recorder_t *recorder);

void mano_recorder_capture_room(mano_recorder_t *recorder,
                                const mano_message_room_state_t *state);

/// Captures an utterance; `scene` is the speaker's scene.
void mano_recorder_capture_chat(mano_recorder_t *recorder,
                                const mano_message_chat_t *chat, int32_t scene);

/// Captures a map-wide broadcast as a speakerless chat event.
void mano_recorder_capture_broadcast(mano_recorder_t *recorder,
                                     const mano_message_broadcast_t *broadcast);

/// Captures one streamed voice chunk of an utterance, assembling its clip
/// until the closing chunk arrives.
void mano_recorder_capture_voice(mano_recorder_t *recorder,
                                 const mano_message_voice_t *message,
                                 const int16_t *samples, size_t frame_count);

void mano_recorder_capture_voice_status(
    mano_recorder_t *recorder, const mano_message_voice_status_t *message);

/// Captures an authoritative global music ordinal, ignoring repeats.
void mano_recorder_capture_music(mano_recorder_t *recorder, uint32_t index);

void mano_recorder_capture_script_state(
    mano_recorder_t *recorder, const mano_message_script_state_t *state);

/// Captures one staged script line and copies its resolved assets under their
/// room-relative names.
void mano_recorder_capture_script_line(mano_recorder_t *recorder,
                                       const mano_message_script_line_t *line,
                                       const mano_play_script_line_t *staged);

/// Captures one authoritative item action outcome and its cached image.
void mano_recorder_capture_item(mano_recorder_t *recorder,
                                const mano_message_item_event_t *event);

/// Advances background copies, encodes and journal flushes.
void mano_recorder_update(mano_recorder_t *recorder);

/// Explicitly saves everything and closes the recording. Nothing may be
/// captured afterwards.
void mano_recorder_finish(mano_recorder_t *recorder);

/// True once the directory is complete and has its done marker.
bool mano_recorder_finished(const mano_recorder_t *recorder);

bool mano_recorder_failed(const mano_recorder_t *recorder);

/// @return Borrowed recording directory.
const char *mano_recorder_directory(const mano_recorder_t *recorder);

#endif // MANO_GAME_RECORDING_RECORDER_H
