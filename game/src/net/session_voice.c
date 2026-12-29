#include "manotete/game/net/session_voice.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/session.h"
#include "manotete/game/net/session_context.h"

#define MANO_RETAINED_VOICE_LIMIT 128U
#define MANO_RETAINED_VOICE_BYTES_LIMIT (32U * 1024U * 1024U)
#define MANO_RETAINED_UTTERANCE_BYTES_LIMIT (16U * 1024U * 1024U)

static bool mano_session_voice_history_mentions(const mano_play_room_t *room,
                                                uint32_t utterance) {
    if (room == NULL) {
        return false;
    }

    for (size_t index = 0U; index < room->history.count; ++index) {
        const mano_play_history_line_t *line = &room->history.items[index];

        if (mano_net_u32_list_contains(line->utterances.items,
                                       line->utterances.count, utterance)) {
            return true;
        }
    }

    return false;
}

mano_retained_voice_t *mano_session_voice_find(const mano_session_t *session,
                                               uint32_t utterance) {
    const mano_session_context_t *ctx =
        (const mano_session_context_t *)mano_session_context(
            (mano_session_t *)session);

    if (ctx == NULL || utterance == 0U) {
        return NULL;
    }

    for (size_t index = 0U; index < ctx->retained_voices.count; ++index) {
        if (ctx->retained_voices.items[index].utterance == utterance) {
            return &ctx->retained_voices.items[index];
        }
    }

    return NULL;
}

void mano_session_voice_retain(mano_session_t *session, uint32_t utterance,
                               int sample_rate, const int16_t *samples,
                               size_t frame_count, bool last) {
    if (session == NULL || utterance == 0U || samples == NULL ||
        frame_count == 0U) {
        return;
    }

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx == NULL) {
        return;
    }

    const size_t incoming = frame_count * sizeof(float);

    if (incoming > MANO_RETAINED_VOICE_BYTES_LIMIT) {
        return;
    }

    if (mano_session_voice_find(session, utterance) == NULL) {
        // Only utterances shown in this room's history are retained, so voice
        // chunks from scenes the listener cannot hear never evict their own.
        if (!mano_session_voice_history_mentions(ctx->room, utterance)) {
            return;
        }

        while (ctx->retained_voices.count > 0U &&
               (ctx->retained_voices.count >= MANO_RETAINED_VOICE_LIMIT ||
                ctx->retained_voice_size + incoming >
                    MANO_RETAINED_VOICE_BYTES_LIMIT)) {
            mano_retained_voice_t *oldest = &ctx->retained_voices.items[0];
            ctx->retained_voice_size -= oldest->sample_count * sizeof(float);
            free(oldest->samples);
            MANO_NET_LIST_REMOVE_AT(&ctx->retained_voices, 0U);
        }

        mano_retained_voice_t created;
        memset(&created, 0, sizeof(created));
        created.utterance = utterance;
        created.sample_rate = sample_rate;
        MANO_NET_LIST_PUSH(&ctx->retained_voices, created);
    }

    mano_retained_voice_t *entry = mano_session_voice_find(session, utterance);

    if (entry == NULL) {
        return;
    }

    if (sample_rate > 0) {
        entry->sample_rate = sample_rate;
    }

    const size_t kept = entry->sample_count * sizeof(float);

    if (kept + incoming > MANO_RETAINED_UTTERANCE_BYTES_LIMIT) {
        entry->capped = true;
    }

    if (!entry->capped) {
        float *grown =
            realloc(entry->samples,
                    (entry->sample_count + frame_count) * sizeof(float));

        if (grown != NULL) {
            entry->samples = grown;

            for (size_t index = 0U; index < frame_count; ++index) {
                entry->samples[entry->sample_count + index] =
                    (float)samples[index] / 32768.0F;
            }

            entry->sample_count += frame_count;
            ctx->retained_voice_size += incoming;
        }
    }

    if (last) {
        entry->complete = true;
    }
}

bool mano_session_voice_available(const mano_session_t *session,
                                  uint32_t utterance) {
    const mano_retained_voice_t *entry =
        (const mano_retained_voice_t *)mano_session_voice_find(session,
                                                               utterance);

    return entry != NULL && entry->complete && entry->sample_count > 0U &&
           entry->sample_rate > 0;
}

void mano_session_voice_play(mano_session_t *session, uint32_t utterance) {
    if (session == NULL || !mano_session_voice_available(session, utterance)) {
        return;
    }

    mano_session_voice_stop(session);
    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx == NULL) {
        return;
    }

    ctx->voice_playing_utterance = utterance;
    ctx->voice_play_started = mano_net_ticks();
}

void mano_session_voice_stop(mano_session_t *session) {
    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx != NULL) {
        ctx->voice_playing_utterance = 0U;
        ctx->voice_play_started = 0ULL;
    }
}

bool mano_session_voice_playing(const mano_session_t *session) {
    const mano_session_context_t *ctx =
        (const mano_session_context_t *)mano_session_context(
            (mano_session_t *)session);

    if (ctx == NULL || ctx->voice_playing_utterance == 0U) {
        return false;
    }

    const mano_retained_voice_t *entry =
        (const mano_retained_voice_t *)mano_session_voice_find(
            session, ctx->voice_playing_utterance);

    if (entry == NULL || entry->sample_rate <= 0) {
        return false;
    }

    const uint64_t duration =
        (uint64_t)entry->sample_count * 1000ULL / (uint64_t)entry->sample_rate;

    return mano_net_ticks() - ctx->voice_play_started <
           (duration > 1ULL ? duration : 1ULL);
}

void mano_session_voice_prepare(mano_session_t *session, uint32_t player_id,
                                const char *sample_path, size_t sample_size) {
    if (session == NULL || sample_path == NULL || sample_size == 0U) {
        return;
    }

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx == NULL) {
        return;
    }

    char *copy = mano_net_str_dup(sample_path, sample_size);

    if (copy == NULL) {
        return;
    }

    char **grown =
        realloc(ctx->voice_prep_paths,
                (ctx->voice_prep_count + 1U) * sizeof(*ctx->voice_prep_paths));

    if (grown == NULL) {
        free(copy);
        return;
    }

    ctx->voice_prep_paths = grown;
    ctx->voice_prep_paths[ctx->voice_prep_count++] = copy;
    (void)player_id;
}
