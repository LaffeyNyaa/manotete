#include "manotete/game/net/server_voice.h"

#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/task_pool.h"
#include "manotete/engine/media/audio.h"
#include "manotete/game/net/moderation.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/server_limits.h"
#include "manotete/game/net/server_packet_io.h"
#include "manotete/game/net/server_state_accessors.h"

#define MANO_SERVER_VOICE_UTTERANCE_BASE 1U

/// Job context for one background preset decode. The pool owns the job while
/// it runs and is joined before the server releases `data`, so borrowing the
/// aggregate for the atomic handoff is safe.
typedef struct mano_preset_decode_job {
    mano_server_data_t *data;
    char *path;
    size_t path_size;
    uint32_t token;
} mano_preset_decode_job_t;

static void preset_decode_run(void *context) {
    mano_preset_decode_job_t *job = (mano_preset_decode_job_t *)context;
    mano_server_data_t *data = job->data;

    mano_clip_result_t clip = mano_audio_decode(job->path, job->path_size);

    uintptr_t handed = MANO_PRESET_DECODE_FAIL;
    uint32_t rate = 0U;
    int16_t *samples = NULL;
    size_t sample_count = 0U;

    if (clip.status == MANO_OK && clip.value != NULL) {
        const int native_rate = mano_clip_sample_rate(clip.value);
        sample_count = mano_clip_sample_count(clip.value);

        if (native_rate > 0 && sample_count != 0U) {
            samples = malloc(sample_count * sizeof(int16_t));

            if (samples != NULL) {
                mano_audio_to_pcm16(mano_clip_const_samples(clip.value),
                                    sample_count, samples);
                rate = (uint32_t)native_rate;
                handed = (uintptr_t)samples;
            }
        }

        mano_clip_destroy(clip.value);
    }

    // Only the decode whose token the start call still wants may answer; a
    // cancelled request leaves the slot for whoever re-armed it.
    uintptr_t expected = (uintptr_t)MANO_PRESET_DECODE_OPEN;

    if (atomic_compare_exchange_strong(&data->preset_decoded_samples, &expected,
                                       handed)) {
        atomic_store(&data->preset_decoded_rate, rate);
        atomic_store(&data->preset_decoded_count, (uint32_t)sample_count);
        atomic_store(&data->preset_decode_token, job->token);
    } else {
        free(samples);
    }

    free(job->path);
    free(job);
}

static void preset_decode_request(mano_server_state_t *state,
                                  mano_server_data_t *data, const char *path) {
    mano_task_pool_t *pool =
        (mano_task_pool_t *)mano_server_state_probe_pool(state);

    if (pool == NULL || path == NULL) {
        return;
    }

    const size_t path_size = strlen(path);

    mano_preset_decode_job_t *job = malloc(sizeof(*job));

    if (job == NULL) {
        return;
    }

    job->path = malloc(path_size + 1U);

    if (job->path == NULL) {
        free(job);
        return;
    }

    memcpy(job->path, path, path_size + 1U);
    job->path_size = path_size;
    job->data = data;
    job->token = data->preset_decode_seq + 1U;
    data->preset_decode_seq = job->token;

    atomic_store(&data->preset_decoded_samples,
                 (uintptr_t)MANO_PRESET_DECODE_OPEN);
    atomic_store(&data->preset_decoded_rate, 0U);
    atomic_store(&data->preset_decoded_count, 0U);

    (void)mano_task_pool_submit(pool,
                                (mano_task_pool_job_t){preset_decode_run, job},
                                (mano_task_pool_job_t){NULL, NULL});
}

/// Broadcasts one voice chunk: the fixed header and its raw PCM travel as a
/// single packet, because the client bounds the payload by the frame count it
/// reads from the same header. The room's scratch buffer is reused across a
/// frame's chunks; the network layer copies before it returns.
static void broadcast_voice_pcm(mano_server_state_t *state,
                                mano_server_data_t *data, uint32_t speaker,
                                bool has_scene, int32_t scene,
                                uint32_t sample_rate, uint32_t utterance,
                                const int16_t *samples, uint32_t frame_count,
                                bool last) {
    (void)data;

    mano_byte_list_t *buffer = mano_server_packet_room_buffer(state);

    if (buffer == NULL) {
        return;
    }

    buffer->count = 0U;

    mano_message_voice_t message;
    memset(&message, 0, sizeof(message));
    message.speaker = speaker;
    message.scene = has_scene ? scene : MANO_NO_SCENE_WIRE;
    message.sample_rate = sample_rate;
    message.frame_count = frame_count;
    message.utterance = utterance;
    message.flags = last ? MANO_VOICE_FLAG_LAST : 0U;

    if (mano_net_byte_list_append(buffer, &message, sizeof(message)) !=
            MANO_OK ||
        (frame_count != 0U && samples != NULL &&
         mano_net_byte_list_append(buffer, samples,
                                   (size_t)frame_count * sizeof(int16_t)) !=
             MANO_OK)) {
        return;
    }

    (void)mano_server_state_send(state, 0U, MANO_MSG_VOICE, buffer->items,
                                 buffer->count, true);
}

/// Broadcasts the speaking phase a client shows while a voice is on air and
/// the clear that ends it.
static void broadcast_voice_status(mano_server_state_t *state, uint32_t speaker,
                                   bool has_scene, int32_t scene,
                                   mano_voice_status_phase_t phase) {
    mano_message_voice_status_t message;
    memset(&message, 0, sizeof(message));
    message.speaker = speaker;
    message.scene = has_scene ? scene : MANO_NO_SCENE_WIRE;
    message.phase = (uint32_t)phase;
    message.padding = 0U;

    (void)mano_server_state_send(state, 0U, MANO_MSG_VOICE_STATUS, &message,
                                 sizeof(message), true);
}

/// Drops every preset voice of `speaker` from the paced list.
static void preset_list_drop_speaker(mano_server_data_t *data,
                                     uint32_t speaker) {
    for (size_t index = 0U; index < data->preset_voices.count;) {
        if (data->preset_voices.items[index].speaker == speaker) {
            free(data->preset_voices.items[index].samples);
            MANO_NET_LIST_REMOVE_AT(&data->preset_voices, index);
        } else {
            ++index;
        }
    }
}

/// Stops one preset voice: a terminal empty chunk closes every client's
/// replay, and the status clear drops the on-air phase.
static void preset_stop_stream(mano_server_state_t *state,
                               mano_server_data_t *data,
                               const mano_preset_voice_t *voice) {
    broadcast_voice_pcm(state, data, voice->speaker, voice->has_scene,
                        voice->scene, voice->sample_rate, voice->utterance,
                        NULL, 0U, true);
    broadcast_voice_status(state, voice->speaker, voice->has_scene,
                           voice->scene, MANO_VOICE_STATUS_CLEAR);
}

void mano_server_start_preset_voice(mano_server_state_t *state,
                                    uint32_t speaker, bool has_scene,
                                    int32_t scene, uint32_t utterance,
                                    const char *path) {
    if (state == NULL || utterance == 0U || path == NULL || path[0] == '\0') {
        return;
    }

    mano_server_data_t *data = mano_server_state_data(state);

    if (data == NULL) {
        return;
    }

    // A newer utterance owns the speaker now; its predecessor neither starts
    // another stream nor keeps decoding.
    preset_list_drop_speaker(data, speaker);

    if (data->preset_decoding != NULL &&
        data->preset_decoding->speaker == speaker) {
        data->preset_decoding = NULL;
        data->preset_decode_seq++;

        // The token bump alone cancels the worker: its answer can no longer
        // match, so the handoff slot stays free for the next request.
        atomic_store(&data->preset_decoded_samples,
                     (uintptr_t)MANO_PRESET_DECODE_OPEN);
    }

    // The stream limit only guards synthesis records; one speaker holds at
    // most one preset stream here, so the list cannot grow past the room.
    mano_preset_voice_t started;
    memset(&started, 0, sizeof(started));
    started.speaker = speaker;
    started.has_scene = has_scene;
    started.scene = scene;
    started.utterance = utterance;
    MANO_NET_LIST_PUSH(&data->preset_voices, started);

    mano_preset_voice_t *voice =
        &data->preset_voices.items[data->preset_voices.count - 1U];

    // A previous stream of this speaker may still hold a tracked record.
    mano_server_voice_stream_publish(state, utterance, speaker, has_scene,
                                     scene, 0U, 0U, false);

    data->preset_decoding = voice;
    preset_decode_request(state, data, path);
}

void mano_server_cancel_preset_voice(mano_server_state_t *state,
                                     uint32_t speaker) {
    if (state == NULL) {
        return;
    }

    mano_server_data_t *data = mano_server_state_data(state);

    if (data == NULL) {
        return;
    }

    for (size_t index = 0U; index < data->preset_voices.count;) {
        mano_preset_voice_t *voice = &data->preset_voices.items[index];

        if (voice->speaker != speaker) {
            ++index;
            continue;
        }

        preset_stop_stream(state, data, voice);

        if (data->preset_decoding == voice) {
            data->preset_decoding = NULL;
            data->preset_decode_seq++;
            atomic_store(&data->preset_decoded_samples,
                         (uintptr_t)MANO_PRESET_DECODE_OPEN);
        }

        free(voice->samples);
        MANO_NET_LIST_REMOVE_AT(&data->preset_voices, index);
    }
}

/// Feeds one decoded preset into the paced list once the worker handed its
/// samples over; a failed decode removes the entry outright.
static void preset_collect_decoded(mano_server_data_t *data,
                                   const uint64_t now) {
    if (data->preset_decoding == NULL) {
        return;
    }

    const uintptr_t handed = atomic_load(&data->preset_decoded_samples);

    if (handed == (uintptr_t)MANO_PRESET_DECODE_OPEN) {
        return;
    }

    mano_preset_voice_t *voice = data->preset_decoding;
    data->preset_decoding = NULL;

    if (handed == MANO_PRESET_DECODE_FAIL) {
        // The waiting bots must not stall on a stream that never plays; the
        // entry leaves the list and the record expires by its own timeout.
        for (size_t index = 0U; index < data->preset_voices.count; ++index) {
            if (&data->preset_voices.items[index] == voice) {
                MANO_NET_LIST_REMOVE_AT(&data->preset_voices, index);
                break;
            }
        }

        return;
    }

    voice->samples = (int16_t *)handed;
    voice->sample_count = atomic_load(&data->preset_decoded_count);
    voice->sample_rate = atomic_load(&data->preset_decoded_rate);
    voice->next_frame = 0U;
    voice->next_ticks = now;
}

/// @return Frames one 20 ms chunk carries at `sample_rate`, at least one.
static uint32_t preset_chunk_frames(uint32_t sample_rate) {
    if (sample_rate == 0U) {
        return 1U;
    }

    const uint32_t frames = sample_rate / (1000U / MANO_PRESET_VOICE_CHUNK_MS);

    return frames != 0U ? frames : 1U;
}

/// True when `speaker` is still someone the room knows. Bots are not peers,
/// so both lists keep a stream alive.
static mano_status_t preset_speaker_live(const mano_server_data_t *data,
                                         uint32_t speaker) {
    if (mano_server_peer_by_id_const(data, speaker) != NULL) {
        return MANO_OK;
    }

    if (data->bots != NULL) {
        const mano_server_bot_list_t *bots =
            mano_server_bots_list((mano_server_bots_t *)data->bots);

        if (bots != NULL) {
            for (size_t index = 0U; index < bots->count; ++index) {
                if (bots->items[index].player_id == speaker &&
                    mano_bot_in_room(bots->items[index].status)) {
                    return MANO_OK;
                }
            }
        }
    }

    return MANO_ERR_INVALID;
}

void mano_server_update_preset_voices(mano_server_state_t *state) {
    if (state == NULL) {
        return;
    }

    mano_server_data_t *data = mano_server_state_data(state);

    if (data == NULL) {
        return;
    }

    const uint64_t now = mano_net_ticks();

    preset_collect_decoded(data, now);

    for (size_t index = 0U; index < data->preset_voices.count;) {
        mano_preset_voice_t *voice = &data->preset_voices.items[index];

        // A script stream belongs to the room rather than to a player, and a
        // headless room has no local player at all, so cutting it on its
        // speaker id would silence every recorded script voice there.
        if (voice->utterance < MANO_SCRIPT_UTTERANCE_BASE &&
            preset_speaker_live(data, voice->speaker) != MANO_OK) {
            preset_stop_stream(state, data, voice);
            free(voice->samples);
            MANO_NET_LIST_REMOVE_AT(&data->preset_voices, index);
            continue;
        }

        // Still decoding: the entry waits for the collect pass.
        if (voice->samples == NULL || voice->sample_rate == 0U) {
            ++index;
            continue;
        }

        const uint32_t frames = preset_chunk_frames(voice->sample_rate);
        bool closed = false;
        uint32_t sent = 0U;

        while (now >= voice->next_ticks) {
            const size_t offset = voice->next_frame;

            const size_t remaining = voice->sample_count - offset;

            const uint32_t count =
                (uint32_t)(frames < remaining ? frames : remaining);

            const bool last = offset + (size_t)count >= voice->sample_count;

            broadcast_voice_pcm(state, data, voice->speaker, voice->has_scene,
                                voice->scene, voice->sample_rate,
                                voice->utterance, voice->samples + offset,
                                count, last);

            // The paced record lets waiting bots speak only after the audio
            // drained; without it they talk over the last words.
            mano_server_voice_stream_publish(
                state, voice->utterance, voice->speaker, voice->has_scene,
                voice->scene, count, voice->sample_rate, last);

            voice->next_frame += count;
            voice->next_ticks += MANO_PRESET_VOICE_CHUNK_MS;

            if (last) {
                closed = true;
                break;
            }

            // A frame that scheduled late sends a couple of chunks at once
            // and then paces again, so the audio never runs dry.
            if (++sent >= MANO_PRESET_VOICE_CATCH_UP_CHUNKS) {
                break;
            }
        }

        if (closed) {
            broadcast_voice_status(state, voice->speaker, voice->has_scene,
                                   voice->scene, MANO_VOICE_STATUS_CLEAR);
            free(voice->samples);
            voice->samples = NULL;
            MANO_NET_LIST_REMOVE_AT(&data->preset_voices, index);
            continue;
        }

        ++index;
    }
}

uint32_t mano_server_next_preset_utterance(mano_server_state_t *state) {
    if (state == NULL) {
        return 0U;
    }

    mano_server_data_t *data = mano_server_state_data(state);

    if (data->preset_utterance < MANO_PRESET_UTTERANCE_BASE) {
        data->preset_utterance = MANO_PRESET_UTTERANCE_BASE;
    }

    const uint32_t utterance = data->preset_utterance++;

    // Wrapping into the synthesis range would collide with its ids, so the
    // counter restarts at the reserved base instead.
    if (data->preset_utterance == 0U) {
        data->preset_utterance = MANO_PRESET_UTTERANCE_BASE;
    }

    return utterance;
}

uint32_t mano_server_synthesize(mano_server_state_t *state, uint32_t speaker,
                                int32_t scene, const char *text,
                                size_t text_size, uint8_t tone) {
    if (state == NULL || text == NULL || text_size == 0U) {
        return 0U;
    }

    mano_server_data_t *data = mano_server_state_data(state);

    if (data == NULL || (!data->voice_synthesis && !data->voice_tone)) {
        return 0U;
    }

    if (mano_moderation_review_chat(text, text_size).blocked) {
        return 0U;
    }

    if (data->voice_streams.count >= MANO_SERVER_VOICE_STREAM_LIMIT) {
        MANO_NET_LIST_REMOVE_AT(&data->voice_streams, 0U);
    }

    const uint64_t now = mano_net_ticks();

    const uint32_t utterance = MANO_SERVER_VOICE_UTTERANCE_BASE +
                               (uint32_t)(data->ticks & 0x7FFFFFFFU);

    MANO_NET_LIST_PUSH(&data->voice_streams, (mano_server_voice_stream_t){0});

    mano_server_voice_stream_t *stream =
        &data->voice_streams.items[data->voice_streams.count - 1U];

    stream->utterance = utterance;
    stream->speaker = speaker;
    stream->has_scene = scene >= 0;
    stream->scene = scene;
    stream->started_ticks = now;
    stream->last_chunk_ticks = now;

    stream->projected_end_ticks =
        now + (uint64_t)(text_size / 8U) * 10ULL + MANO_SERVER_VOICE_STALL_MS;

    // A streamed synthesis announces its speaking phase here; the preset
    // path broadcasts the same phase from its own pacing loop instead.
    broadcast_voice_status(state, speaker, scene >= 0, scene,
                           MANO_VOICE_STATUS_SYNTHESIZING);

    (void)tone;
    return utterance;
}

void mano_server_voice_stream_publish(mano_server_state_t *state,
                                      uint32_t utterance, uint32_t speaker,
                                      bool has_scene, int32_t scene,
                                      uint32_t frame_count,
                                      uint32_t sample_rate, bool last) {
    if (state == NULL || utterance == 0U) {
        return;
    }

    mano_server_data_t *data = mano_server_state_data(state);
    const uint64_t now = mano_net_ticks();

    for (size_t index = 0U; index < data->voice_streams.count; ++index) {
        mano_server_voice_stream_t *stream = &data->voice_streams.items[index];

        if (stream->utterance != utterance || stream->speaker != speaker) {
            continue;
        }

        // Rounded up, because a fraction of a millisecond lost per chunk
        // would accumulate into a projected end that drifts ahead of the
        // real audio and lets a bot speak over its last words.
        const uint64_t duration =
            sample_rate != 0U
                ? ((uint64_t)frame_count * 1000ULL + sample_rate - 1U) /
                      sample_rate
                : 0ULL;

        const uint64_t base = stream->projected_end_ticks > now
                                  ? stream->projected_end_ticks
                                  : now;

        stream->projected_end_ticks = base + duration;
        stream->last_chunk_ticks = now;
        stream->chunk_seen = stream->chunk_seen || frame_count != 0U;
        stream->terminal_seen = stream->terminal_seen || last;
        return;
    }

    // The room stops a speaker's previous utterance the way the dialog does,
    // so a wait on that one must resolve the moment this one publishes.
    for (size_t index = 0U; index < data->voice_streams.count;) {
        if (data->voice_streams.items[index].speaker == speaker) {
            MANO_NET_LIST_REMOVE_AT(&data->voice_streams, index);
        } else {
            ++index;
        }
    }

    MANO_NET_LIST_PUSH(&data->voice_streams, (mano_server_voice_stream_t){0});

    mano_server_voice_stream_t *stream =
        &data->voice_streams.items[data->voice_streams.count - 1U];

    stream->utterance = utterance;
    stream->speaker = speaker;
    stream->has_scene = has_scene;
    stream->scene = scene;
    stream->started_ticks = now;
    stream->last_chunk_ticks = now;
    stream->chunk_seen = frame_count != 0U;
    stream->terminal_seen = last;

    if (sample_rate > 0U) {
        stream->projected_end_ticks =
            now +
            ((uint64_t)frame_count * 1000ULL + sample_rate - 1U) / sample_rate;
    }
}

bool mano_server_voice_stream_finished_at(const mano_server_data_t *data,
                                          uint32_t utterance, uint64_t *out) {
    if (data == NULL || utterance == 0U) {
        return false;
    }

    const uint64_t now = mano_net_ticks();

    for (size_t index = 0U; index < data->voice_streams.count; ++index) {
        const mano_server_voice_stream_t *stream =
            &data->voice_streams.items[index];

        if (stream->utterance != utterance) {
            continue;
        }

        mano_server_voice_stream_t *writable =
            &((mano_server_data_t *)data)->voice_streams.items[index];

        if (writable->finished_ticks == 0ULL) {
            if (writable->terminal_seen) {
                if (now < writable->projected_end_ticks) {
                    return false;
                }

                writable->finished_ticks = writable->projected_end_ticks;
            } else if (writable->chunk_seen) {
                if (now < writable->projected_end_ticks ||
                    now - writable->last_chunk_ticks <
                        MANO_SERVER_VOICE_STALL_MS) {
                    return false;
                }

                writable->finished_ticks = now;
            } else {
                if (now - writable->started_ticks <
                    MANO_SERVER_VOICE_START_TIMEOUT_MS) {
                    return false;
                }

                writable->finished_ticks = now;
            }
        }

        if (out != NULL) {
            *out = writable->finished_ticks + MANO_SERVER_VOICE_TAIL_MARGIN_MS;
        }

        return true;
    }

    if (out != NULL) {
        *out = now;
    }

    return true;
}

void mano_server_voice_forget_speaker(mano_server_data_t *data,
                                      uint32_t speaker) {
    if (data == NULL) {
        return;
    }

    for (size_t index = 0U; index < data->voice_streams.count;) {
        if (data->voice_streams.items[index].speaker == speaker) {
            MANO_NET_LIST_REMOVE_AT(&data->voice_streams, index);
        } else {
            ++index;
        }
    }

    // A speaker that left the room stops its recording without a terminal
    // chunk, because nothing is on air for it anymore.
    for (size_t index = 0U; index < data->preset_voices.count;) {
        if (data->preset_voices.items[index].speaker == speaker) {
            if (data->preset_decoding == &data->preset_voices.items[index]) {
                data->preset_decoding = NULL;
                data->preset_decode_seq++;
                atomic_store(&data->preset_decoded_samples,
                             (uintptr_t)MANO_PRESET_DECODE_OPEN);
            }

            free(data->preset_voices.items[index].samples);
            MANO_NET_LIST_REMOVE_AT(&data->preset_voices, index);
        } else {
            ++index;
        }
    }
}
