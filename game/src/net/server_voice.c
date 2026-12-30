#include "manotete/game/net/server_voice.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/game/net/moderation.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/server_limits.h"
#include "manotete/game/net/server_packet_io.h"
#include "manotete/game/net/server_state_accessors.h"

#define MANO_SERVER_VOICE_UTTERANCE_BASE 1U
#define MANO_SERVER_PCM_FRAME_MS 20U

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
}

void mano_server_start_preset_voice(mano_server_state_t *state,
                                    uint32_t speaker, bool has_scene,
                                    int32_t scene, uint32_t utterance,
                                    const int16_t *samples, size_t sample_count,
                                    uint32_t sample_rate) {
    (void)samples;
    (void)sample_count;
    (void)speaker;
    (void)has_scene;
    (void)scene;

    if (state != NULL && utterance != 0U) {
        mano_server_voice_stream_publish(state, utterance, speaker, has_scene,
                                         scene, 0U, sample_rate, false);
    }
}

void mano_server_cancel_preset_voice(mano_server_state_t *state,
                                     uint32_t speaker) {
    if (state == NULL) {
        return;
    }

    mano_server_data_t *data = mano_server_state_data(state);

    for (size_t index = 0U; index < data->voice_streams.count;) {
        if (data->voice_streams.items[index].speaker == speaker &&
            data->voice_streams.items[index].utterance >=
                MANO_PRESET_UTTERANCE_BASE) {
            MANO_NET_LIST_REMOVE_AT(&data->voice_streams, index);
        } else {
            ++index;
        }
    }
}

void mano_server_update_preset_voices(mano_server_state_t *state) {
    if (state == NULL) {
        return;
    }

    const uint64_t now = mano_net_ticks();
    mano_server_data_t *data = mano_server_state_data(state);

    for (size_t index = 0U; index < data->voice_streams.count;) {
        mano_server_voice_stream_t *stream = &data->voice_streams.items[index];

        if (stream->utterance >= MANO_PRESET_UTTERANCE_BASE &&
            stream->terminal_seen &&
            now - stream->finished_ticks >= MANO_SERVER_VOICE_TAIL_MARGIN_MS) {
            MANO_NET_LIST_REMOVE_AT(&data->voice_streams, index);
        } else {
            ++index;
        }
    }
}
