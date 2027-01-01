#include "manotete/game/net/session_voice.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/assets/voice.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/lobby_form.h"
#include "manotete/game/data/store.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/session.h"
#include "manotete/game/net/session_context.h"
#include "manotete/game/net/session_private.h"

#define MANO_RETAINED_VOICE_LIMIT 128U
#define MANO_RETAINED_VOICE_BYTES_LIMIT (32U * 1024U * 1024U)
#define MANO_RETAINED_UTTERANCE_BYTES_LIMIT (16U * 1024U * 1024U)

static mano_status_t
mano_session_voice_history_mentions(const mano_play_room_t *room,
                                    uint32_t utterance) {
    if (room == NULL) {
        return MANO_ERR_INVALID;
    }

    for (size_t index = 0U; index < room->history.count; ++index) {
        const mano_play_history_line_t *line = &room->history.items[index];

        if (mano_net_u32_list_contains(line->utterances.items,
                                       line->utterances.count, utterance)) {
            return MANO_OK;
        }
    }

    return MANO_ERR_INVALID;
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
        if (mano_session_voice_history_mentions(ctx->room, utterance) !=
            MANO_OK) {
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

static bool voice_path_queued(const mano_session_context_t *ctx,
                              const char *path, size_t size) {
    for (size_t index = 0U; index < ctx->voice_prep_count; ++index) {
        const char *known = ctx->voice_prep_paths[index];

        if (known != NULL && strlen(known) == size &&
            memcmp(known, path, size) == 0) {
            return true;
        }
    }

    return false;
}

static void voice_submit(mano_session_t *session, const char *path,
                         size_t size) {
    if (session == NULL || path == NULL || size == 0U) {
        return;
    }

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx == NULL || ctx->room == NULL || !ctx->room->voice_synthesis ||
        voice_path_queued(ctx, path, size)) {
        return;
    }

    char *copy = mano_net_str_dup(path, size);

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

    if (ctx->voice != NULL &&
        mano_asset_voice_state((const mano_asset_voice_t *)ctx->voice) ==
            MANO_ASSET_VOICE_STATE_READY &&
        mano_asset_voice_prepared((const mano_asset_voice_t *)ctx->voice, copy,
                                  size) != MANO_OK) {
        mano_asset_voice_prepare((mano_asset_voice_t *)ctx->voice, copy, size);
    }
}

void mano_session_voice_prepare(mano_session_t *session, uint32_t player_id,
                                const char *sample_path, size_t sample_size) {
    (void)player_id;
    voice_submit(session, sample_path, sample_size);
}

mano_voice_prep_state_t
mano_session_voice_prep_progress(const mano_session_t *session) {
    mano_voice_prep_state_t state = {0U, 0U};

    if (session == NULL) {
        return state;
    }

    const mano_session_context_t *ctx =
        (const mano_session_context_t *)mano_session_context(
            (mano_session_t *)session);

    if (ctx == NULL) {
        return state;
    }

    state.total = ctx->voice_prep_count;

    if (ctx->voice == NULL) {
        state.done = state.total;
        return state;
    }

    const size_t pending = mano_asset_voice_prepare_pending(
        (const mano_asset_voice_t *)ctx->voice);

    state.done = pending < state.total ? state.total - pending : 0U;
    return state;
}

static void voice_submit_player(mano_session_t *session,
                                const mano_play_player_t *player) {
    if (player == NULL) {
        return;
    }

    const char *voice = player->character.voice;

    if (voice != NULL && voice[0] != '\0') {
        voice_submit(session, voice, strlen(voice));
        return;
    }

    const char *rel = player->character.voice_rel;

    if (rel == NULL || rel[0] == '\0') {
        return;
    }

    char *path = mano_session_private_resource_path(
        session, player->info.resource_owner, rel, strlen(rel));

    if (path != NULL) {
        voice_submit(session, path, strlen(path));
        free(path);
    }
}

void mano_session_voice_prep_queue(mano_session_t *session) {
    if (session == NULL) {
        return;
    }

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx == NULL || ctx->room == NULL || !ctx->host ||
        !ctx->room->voice_synthesis || ctx->voice == NULL ||
        mano_asset_voice_state((const mano_asset_voice_t *)ctx->voice) !=
            MANO_ASSET_VOICE_STATE_READY) {
        return;
    }

    for (size_t index = 0U; index < ctx->room->players.count; ++index) {
        voice_submit_player(session, &ctx->room->players.items[index]);
    }

    if (ctx->game == NULL) {
        return;
    }

    const mano_game_t *game = (const mano_game_t *)ctx->game;
    const mano_lobby_state_t *form =
        mano_lobby_form_state(mano_game_lobby((mano_game_t *)game));
    const mano_character_list_t *characters =
        mano_store_characters(mano_game_data(game));

    if (form == NULL || characters == NULL) {
        return;
    }

    for (size_t role = 0U; role < form->prepared_roles.count; ++role) {
        const char *wanted = form->prepared_roles.items[role].character_id;

        if (wanted == NULL || wanted[0] == '\0') {
            continue;
        }

        for (size_t index = 0U; index < characters->count; ++index) {
            const mano_character_t *character = &characters->items[index];

            if (character->id == NULL || strcmp(character->id, wanted) != 0) {
                continue;
            }

            if (character->voice != NULL && character->voice[0] != '\0') {
                const mano_text_result_t path =
                    mano_game_absolute_path(game, character->voice);

                if (path.status == MANO_OK && path.text != NULL) {
                    voice_submit(session, path.text, strlen(path.text));
                }

                free(path.text);
            }

            break;
        }
    }
}
