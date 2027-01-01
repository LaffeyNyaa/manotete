#ifndef MANO_GAME_RECORDING_PLAYBACK_OUTPUT_H
#define MANO_GAME_RECORDING_PLAYBACK_OUTPUT_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/media/audio.h"
#include "manotete/engine/media/clip.h"
#include "manotete/game/play/room_types.h"
#include "manotete/game/recording/event_types.h"

/// Queues one timeline voice at its recorded position, trimmed to the offset
/// the playhead already passed. A NULL audio device leaves decoding and
/// scheduling working without output.
void mano_playback_output_append_timeline_voice(
    const mano_audio_t *audio, const mano_play_room_t *room,
    const mano_recording_voice_event_t *voice, const mano_clip_t *clip,
    uint64_t offset_ms, const void *owner);

/// Plays one history clip centered and dry; false when the clip cannot sound.
bool mano_playback_output_append_history_voice(const mano_audio_t *audio,
                                               const mano_clip_t *clip,
                                               const void *owner);

/// Stops every voice queued under one owner and leaves the others sounding.
void mano_playback_output_stop_owner_voices(const mano_audio_t *audio,
                                            const void *owner);

#endif // MANO_GAME_RECORDING_PLAYBACK_OUTPUT_H
