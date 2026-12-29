#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/media/audio.h"
#include "manotete/game/item/item.h"
#include "manotete/game/recording/asset_copy_builder.h"
#include "manotete/game/recording/capture_journal.h"
#include "manotete/game/recording/definition.h"
#include "manotete/game/recording/event.h"
#include "manotete/game/recording/recorder.h"
#include "manotete/game/recording/recorder_shared.h"
#include "manotete/game/recording/recording_text.h"

typedef struct mano_recorder_voice_assembly {
    uint64_t key;
    int16_t *samples;
    size_t sample_count;
    size_t capacity;
    uint32_t sample_rate;
    bool has_scene;
    int32_t scene;
    uint64_t start_ms;
    bool started;
} mano_recorder_voice_assembly_t;

typedef struct mano_recorder_voice_job {
    mano_capture_journal_t *journal;
    char *directory;
    char *file;
    int16_t *samples;
    size_t sample_count;
    uint32_t speaker;
    uint32_t utterance;
    uint32_t sample_rate;
    bool has_scene;
    int32_t scene;
    uint64_t start_ms;
    uint64_t start_ticks;
} mano_recorder_voice_job_t;

struct mano_recorder_capture {
    uint32_t voice_counter;
    bool music_seen;
    uint32_t last_music_index;
    mano_recorder_voice_assembly_t *assemblies;
    size_t assembly_count;
    size_t assembly_capacity;
    mano_recorder_string_set_t recorded_characters;
    mano_recorder_string_set_t recorded_script_assets;
    mano_recorder_string_set_t recorded_item_assets;
    uint8_t (*pending_item_images)[MANO_RECORDING_HASH_SIZE];
    size_t pending_item_image_count;
    size_t pending_item_image_capacity;
};

mano_recorder_capture_t *mano_recorder_capture_create(void) {
    return calloc(1U, sizeof(mano_recorder_capture_t));
}

void mano_recorder_capture_destroy(mano_recorder_capture_t *capture) {
    if (capture == NULL) {
        return;
    }

    for (size_t i = 0U; i < capture->assembly_count; ++i) {
        free(capture->assemblies[i].samples);
    }

    free(capture->assemblies);
    mano_recorder_string_set_destroy(&capture->recorded_characters);
    mano_recorder_string_set_destroy(&capture->recorded_script_assets);
    mano_recorder_string_set_destroy(&capture->recorded_item_assets);
    free(capture->pending_item_images);
    free(capture);
}

bool mano_recorder_capture_mark_character(mano_recorder_capture_t *capture,
                                          const char *id, size_t id_size) {
    if (capture == NULL) {
        return false;
    }

    return mano_recorder_string_set_add(&capture->recorded_characters, id,
                                        id_size);
}

void mano_recorder_capture_seed_music(mano_recorder_capture_t *capture,
                                      uint32_t index) {
    if (capture == NULL) {
        return;
    }

    capture->music_seen = true;
    capture->last_music_index = index;
}

static void capture_voice_run(void *context) {
    mano_recorder_voice_job_t *job = context;

    mano_text_result_t path = mano_definition_voice_path(
        job->directory, strlen(job->directory), job->file, strlen(job->file));

    if (path.status == MANO_OK) {
        mano_clip_result_t decoded = mano_audio_from_pcm16(
            job->samples, job->sample_count, (int)job->sample_rate);

        if (decoded.status == MANO_OK && decoded.value != NULL) {
            mano_mono_pcm_t pcm = {
                .samples =
                    (const float *)mano_clip_const_samples(decoded.value),
                .sample_count = mano_clip_sample_count(decoded.value),
                .sample_rate = mano_clip_sample_rate(decoded.value),
            };

            if (mano_audio_encode_ogg_mono(path.text, strlen(path.text), &pcm,
                                           1U) == MANO_OK) {
                mano_encoded_voice_t result = {0};
                result.time_ms = (uint64_t)SDL_GetTicks() - job->start_ticks;
                result.voice.speaker = job->speaker;
                result.voice.has_scene = job->has_scene;
                result.voice.scene = job->scene;
                result.voice.utterance = job->utterance;
                result.voice.start_ms = job->start_ms;

                result.voice.duration_ms =
                    (uint64_t)job->sample_count * 1000U / job->sample_rate;

                result.voice.file = job->file;
                mano_capture_journal_push_voice(job->journal, &result);
                job->file = NULL;
            }

            mano_clip_destroy(decoded.value);
        }

        free(path.text);
    }

    if (job->file != NULL) {
        mano_log_message_args(MANO_LOG_LEVEL_WARNING, "logFileWriteFailed",
                              path.text != NULL ? path.text : "",
                              "voice encode failed");
    }
}

static void capture_voice_discard(void *context) {
    mano_recorder_voice_job_t *job = context;
    free(job->directory);
    free(job->file);
    free(job->samples);
    free(job);
}

static void capture_submit_voice(mano_recorder_t *recorder,
                                 const mano_recorder_voice_assembly_t *a,
                                 uint32_t speaker, uint32_t utterance,
                                 uint64_t start_ticks) {
    mano_recorder_capture_t *capture = mano_recorder_capture_state(recorder);

    if (capture == NULL) {
        return;
    }

    char name[32];
    int size = snprintf(name, sizeof(name), "%u.ogg", capture->voice_counter++);

    if (size <= 0) {
        return;
    }

    mano_capture_journal_t *journal = mano_recorder_journal(recorder);
    const char *directory = mano_recorder_directory(recorder);
    mano_recorder_voice_job_t *job = calloc(1U, sizeof(*job));

    if (job == NULL) {
        return;
    }

    job->journal = journal;
    job->directory = mano_recorder_copy_text(directory, strlen(directory));
    job->file = mano_recorder_copy_text(name, (size_t)size);
    job->samples = a->samples;
    job->sample_count = a->sample_count;
    job->speaker = speaker;
    job->utterance = utterance;
    job->sample_rate = a->sample_rate;
    job->has_scene = a->has_scene;
    job->scene = a->scene;
    job->start_ms = a->start_ms;
    job->start_ticks = start_ticks;

    if (job->directory == NULL || job->file == NULL) {
        capture_voice_discard(job);
        return;
    }

    mano_capture_work_t work = {
        .run = capture_voice_run,
        .discard = capture_voice_discard,
        .context = job,
    };

    if (!mano_capture_journal_submit(journal, work)) {
        capture_voice_discard(job);
    }
}

static void capture_queue_script_asset(mano_recorder_t *recorder,
                                       const char *rel, const char *source) {
    mano_recorder_capture_t *capture = mano_recorder_capture_state(recorder);

    if (capture == NULL || rel == NULL || rel[0] == '\0' || source == NULL ||
        source[0] == '\0' ||
        !mano_recorder_string_set_add(&capture->recorded_script_assets, rel,
                                      strlen(rel))) {
        return;
    }

    mano_asset_copy_list_t copies = {0};

    (void)mano_asset_copy_builder_add_copy(&copies, source, strlen(source), rel,
                                           strlen(rel));

    mano_recorder_queue_assets(recorder, &copies);
    mano_asset_copy_list_destroy(&copies);
}

static void capture_queue_item_image(mano_recorder_t *recorder,
                                     const uint8_t hash[32]) {
    mano_recorder_capture_t *capture = mano_recorder_capture_state(recorder);

    if (capture == NULL) {
        return;
    }

    mano_sha256_digest_t digest = {0};
    memcpy(digest.bytes, hash, 32U);
    char *rel = mano_item_image_rel(digest).text;

    if (rel == NULL || !mano_recorder_string_set_add(
                           &capture->recorded_item_assets, rel, strlen(rel))) {
        free(rel);
        return;
    }

    mano_session_t *session = mano_recorder_session(recorder);

    char *source = session != NULL
                       ? mano_session_item_image_path(session, hash).text
                       : NULL;

    if (source == NULL || source[0] == '\0') {
        free(source);

        if (capture->pending_item_image_count ==
            capture->pending_item_image_capacity) {
            size_t next = capture->pending_item_image_capacity == 0U
                              ? 8U
                              : capture->pending_item_image_capacity * 2U;

            uint8_t (*block)[32] =
                realloc(capture->pending_item_images,
                        next * sizeof(*capture->pending_item_images));

            if (block == NULL) {
                free(rel);
                return;
            }

            capture->pending_item_images = block;
            capture->pending_item_image_capacity = next;
        }

        memcpy(
            capture->pending_item_images[capture->pending_item_image_count++],
            hash, 32U);
    } else {
        mano_asset_copy_list_t copies = {0};

        (void)mano_asset_copy_builder_add_copy(&copies, source, strlen(source),
                                               rel, strlen(rel));

        mano_recorder_queue_assets(recorder, &copies);
        mano_asset_copy_list_destroy(&copies);
        free(source);
    }

    free(rel);
}

void mano_recorder_capture_retry_item_images(mano_recorder_t *recorder) {
    mano_recorder_capture_t *capture = mano_recorder_capture_state(recorder);
    mano_session_t *session = mano_recorder_session(recorder);

    if (capture == NULL || session == NULL) {
        return;
    }

    size_t kept = 0U;

    for (size_t i = 0U; i < capture->pending_item_image_count; ++i) {
        const uint8_t *hash = capture->pending_item_images[i];
        char *source = mano_session_item_image_path(session, hash).text;

        if (source == NULL || source[0] == '\0') {
            free(source);

            if (kept != i) {
                memcpy(capture->pending_item_images[kept], hash, 32U);
            }

            ++kept;
            continue;
        }

        mano_sha256_digest_t digest = {0};
        memcpy(digest.bytes, hash, 32U);
        char *rel = mano_item_image_rel(digest).text;

        if (rel != NULL) {
            mano_asset_copy_list_t copies = {0};

            (void)mano_asset_copy_builder_add_copy(
                &copies, source, strlen(source), rel, strlen(rel));

            mano_recorder_queue_assets(recorder, &copies);
            mano_asset_copy_list_destroy(&copies);
            free(rel);
        }

        free(source);
    }

    capture->pending_item_image_count = kept;
}

void mano_recorder_capture_room(mano_recorder_t *recorder,
                                const mano_message_room_state_t *state) {
    if (recorder == NULL || state == NULL ||
        mano_recorder_finishing(recorder)) {
        return;
    }

    mano_recording_event_t value = {0};
    value.time_ms = mano_recorder_ticks(recorder);
    value.kind = MANO_EVENT_KIND_ROOM;
    mano_recording_room_event_t *dst = &value.room;
    memcpy(dst->room_name, state->room_name, sizeof(dst->room_name));
    memcpy(dst->map_id, state->map_id, sizeof(dst->map_id));
    memcpy(dst->map_name, state->map_name, sizeof(dst->map_name));
    dst->capacity = state->capacity;
    dst->count = state->count;
    dst->voice_synthesis = state->voice_synthesis;
    dst->voice_translation = state->voice_translation;
    dst->voice_online = state->voice_online;
    dst->mt_online = state->mt_online;
    dst->voice_fish = state->voice_fish;
    dst->voice_tone = state->voice_tone;

    for (size_t i = 0U; i < state->count && i < MANO_MAX_PLAYERS &&
                        i < MANO_RECORDING_MAX_PLAYERS;
         ++i) {
        const mano_message_player_t *s = &state->players[i];
        mano_recording_message_player_t *d = &dst->players[i];
        d->id = s->id;
        d->resource_owner = s->resource_owner;
        d->stand = s->stand;
        d->expression = s->expression;
        d->scene = s->scene;
        d->ping = s->ping;
        d->in_game = s->in_game;
        d->joined = s->joined;
        d->synced = s->synced;
        memcpy(d->nickname, s->nickname, sizeof(d->nickname));
        memcpy(d->character_id, s->character_id, sizeof(d->character_id));
        memcpy(d->character_name, s->character_name, sizeof(d->character_name));
        memcpy(d->color, s->color, 3U);
        d->virtual_role = s->virtual_role;
        d->observer = s->observer;
        d->bot = s->bot;
    }

    mano_capture_journal_push(mano_recorder_journal(recorder), &value);

    const mano_session_context_t *context =
        mano_recorder_session(recorder) != NULL
            ? mano_session_context(mano_recorder_session(recorder))
            : NULL;

    if (context != NULL && context->room != NULL) {
        for (size_t i = 0U; i < context->room->players.count; ++i) {
            mano_recorder_record_character(recorder, context,
                                           &context->room->players.items[i]);
        }
    }
}

void mano_recorder_capture_chat(mano_recorder_t *recorder,
                                const mano_message_chat_t *chat,
                                int32_t scene) {
    if (recorder == NULL || chat == NULL || mano_recorder_finishing(recorder)) {
        return;
    }

    size_t text_size = 0U;

    const char *text =
        mano_wire_text(chat->text, sizeof(chat->text), &text_size);

    mano_recording_event_t value = {0};
    value.time_ms = mano_recorder_ticks(recorder);
    value.kind = MANO_EVENT_KIND_CHAT;
    value.chat.speaker = chat->speaker;
    value.chat.has_scene = scene >= 0;
    value.chat.scene = scene;
    value.chat.utterance = chat->utterance;
    value.chat.preset_voiced = chat->preset_voiced != 0U;
    value.chat.text = mano_recorder_copy_text(text, text_size);
    mano_capture_journal_push(mano_recorder_journal(recorder), &value);
    mano_recording_event_destroy(&value);
}

void mano_recorder_capture_broadcast(
    mano_recorder_t *recorder, const mano_message_broadcast_t *broadcast) {
    if (recorder == NULL || broadcast == NULL ||
        mano_recorder_finishing(recorder)) {
        return;
    }

    size_t text_size = 0U;

    const char *text =
        mano_wire_text(broadcast->text, sizeof(broadcast->text), &text_size);

    mano_recording_event_t value = {0};
    value.time_ms = mano_recorder_ticks(recorder);
    value.kind = MANO_EVENT_KIND_CHAT;
    value.chat.text = mano_recorder_copy_text(text, text_size);
    mano_capture_journal_push(mano_recorder_journal(recorder), &value);
    mano_recording_event_destroy(&value);
}

void mano_recorder_capture_voice(mano_recorder_t *recorder,
                                 const mano_message_voice_t *message,
                                 const int16_t *samples, size_t frame_count) {
    if (recorder == NULL || message == NULL ||
        mano_recorder_finishing(recorder) || message->speaker == 0U) {
        return;
    }

    mano_recorder_capture_t *capture = mano_recorder_capture_state(recorder);

    if (capture == NULL) {
        return;
    }

    uint64_t key =
        ((uint64_t)message->speaker << 32U) | (uint64_t)message->utterance;

    size_t found = capture->assembly_count;

    for (size_t i = 0U; i < capture->assembly_count; ++i) {
        if (capture->assemblies[i].key == key) {
            found = i;
            break;
        }
    }

    bool last = (message->flags & MANO_VOICE_FLAG_LAST) != 0U;

    if (frame_count > 0U) {
        if (samples == NULL || message->sample_rate == 0U) {
            return;
        }

        if (found == capture->assembly_count) {
            if (capture->assembly_count == capture->assembly_capacity) {
                size_t next = capture->assembly_capacity == 0U
                                  ? 8U
                                  : capture->assembly_capacity * 2U;

                mano_recorder_voice_assembly_t *items =
                    realloc(capture->assemblies, next * sizeof(*items));

                if (items == NULL) {
                    return;
                }

                capture->assemblies = items;
                capture->assembly_capacity = next;
            }

            found = capture->assembly_count++;

            memset(&capture->assemblies[found], 0,
                   sizeof(capture->assemblies[found]));

            capture->assemblies[found].key = key;
            capture->assemblies[found].has_scene = message->scene >= 0;
            capture->assemblies[found].scene = message->scene;
        }

        mano_recorder_voice_assembly_t *a = &capture->assemblies[found];

        if (!a->started) {
            a->started = true;
            a->start_ms = mano_recorder_ticks(recorder);
            a->sample_rate = message->sample_rate;
        }

        size_t needed = a->sample_count + frame_count;

        if (needed > a->capacity) {
            size_t next = a->capacity == 0U ? 1024U : a->capacity;

            while (next < needed) {
                next *= 2U;
            }

            int16_t *block = realloc(a->samples, next * sizeof(*block));

            if (block == NULL) {
                return;
            }

            a->samples = block;
            a->capacity = next;
        }

        memcpy(a->samples + a->sample_count, samples,
               frame_count * sizeof(*samples));

        a->sample_count = needed;
    }

    if (!last || found >= capture->assembly_count) {
        return;
    }

    mano_recorder_voice_assembly_t assembly = capture->assemblies[found];
    capture->assemblies[found] = (mano_recorder_voice_assembly_t){0};

    if (assembly.sample_count == 0U || assembly.sample_rate == 0U) {
        free(assembly.samples);
        return;
    }

    capture_submit_voice(recorder, &assembly, message->speaker,
                         message->utterance,
                         mano_recorder_start_ticks(recorder));

    free(assembly.samples);
}

void mano_recorder_capture_voice_status(
    mano_recorder_t *recorder, const mano_message_voice_status_t *message) {
    if (recorder == NULL || message == NULL ||
        mano_recorder_finishing(recorder)) {
        return;
    }

    mano_recording_event_t value = {0};
    value.time_ms = mano_recorder_ticks(recorder);
    value.kind = MANO_EVENT_KIND_VOICE_STATUS;
    value.status.speaker = message->speaker;
    value.status.has_scene = message->scene >= 0;
    value.status.scene = message->scene;
    value.status.phase = message->phase;
    mano_capture_journal_push(mano_recorder_journal(recorder), &value);
}

void mano_recorder_capture_music(mano_recorder_t *recorder, uint32_t index) {
    if (recorder == NULL || mano_recorder_finishing(recorder)) {
        return;
    }

    mano_recorder_capture_t *capture = mano_recorder_capture_state(recorder);

    if (capture == NULL || index == MANO_RECORDING_NO_MUSIC_INDEX ||
        (capture->music_seen && capture->last_music_index == index)) {
        return;
    }

    mano_recording_event_t value = {0};
    value.time_ms = mano_recorder_ticks(recorder);
    value.kind = MANO_EVENT_KIND_MUSIC;
    value.music.index = index;
    mano_capture_journal_push(mano_recorder_journal(recorder), &value);
    capture->music_seen = true;
    capture->last_music_index = index;
}

void mano_recorder_capture_script_state(
    mano_recorder_t *recorder, const mano_message_script_state_t *state) {
    if (recorder == NULL || state == NULL ||
        mano_recorder_finishing(recorder)) {
        return;
    }

    size_t name_size = 0U;

    const char *name =
        mano_wire_text(state->name, sizeof(state->name), &name_size);

    mano_recording_event_t value = {0};
    value.time_ms = mano_recorder_ticks(recorder);
    value.kind = MANO_EVENT_KIND_SCRIPT_STATE;
    value.script_state.active = state->active != 0U;
    value.script_state.name = mano_recorder_copy_text(name, name_size);
    value.script_state.total_lines = state->total_lines;
    mano_capture_journal_push(mano_recorder_journal(recorder), &value);
    mano_recording_event_destroy(&value);
}

void mano_recorder_capture_script_line(mano_recorder_t *recorder,
                                       const mano_message_script_line_t *line,
                                       const mano_play_script_line_t *staged) {
    if (recorder == NULL || line == NULL || staged == NULL ||
        mano_recorder_finishing(recorder)) {
        return;
    }

    size_t actors = line->actor_count < MANO_RECORDING_MAX_SCRIPT_ACTORS
                        ? line->actor_count
                        : MANO_RECORDING_MAX_SCRIPT_ACTORS;

    mano_recording_event_t value = {0};
    value.time_ms = mano_recorder_ticks(recorder);
    value.kind = MANO_EVENT_KIND_SCRIPT_LINE;
    mano_recording_script_line_event_t *dst = &value.script_line;
    dst->line = line->line;
    dst->total_lines = line->total_lines;
    dst->utterance = line->utterance;
    dst->voiced = line->voiced != 0U;
    dst->preset_voiced = line->preset_voiced != 0U;
    dst->echo = line->echo != 0U;
    size_t size = 0U;

    const char *text =
        mano_wire_text(line->background, sizeof(line->background), &size);

    dst->background = mano_recorder_copy_text(text, size);
    text = mano_wire_text(line->name, sizeof(line->name), &size);
    dst->name = mano_recorder_copy_text(text, size);
    memcpy(dst->color, line->color, 3U);
    text = mano_wire_text(line->text, sizeof(line->text), &size);
    dst->text = mano_recorder_copy_text(text, size);

    for (size_t i = 0U; i < actors; ++i) {
        if (dst->actors.count == dst->actors.capacity) {
            size_t next =
                dst->actors.capacity == 0U ? 4U : dst->actors.capacity * 2U;

            mano_recording_script_actor_event_t *items =
                realloc(dst->actors.items, next * sizeof(*items));

            if (items == NULL) {
                break;
            }

            dst->actors.items = items;
            dst->actors.capacity = next;
        }

        const mano_message_script_actor_t *s = &line->actors[i];

        mano_recording_script_actor_event_t *d =
            &dst->actors.items[dst->actors.count++];

        memset(d, 0, sizeof(*d));
        text = mano_wire_text(s->sprite, sizeof(s->sprite), &size);
        d->sprite = mano_recorder_copy_text(text, size);
        d->position = s->position;
        d->humanoid = s->humanoid != 0U;
    }

    capture_queue_script_asset(recorder, dst->background, staged->background);

    size_t resolved =
        actors < staged->actors.count ? actors : staged->actors.count;

    for (size_t i = 0U; i < resolved; ++i) {
        capture_queue_script_asset(recorder, dst->actors.items[i].sprite,
                                   staged->actors.items[i].sprite);
    }

    mano_capture_journal_push(mano_recorder_journal(recorder), &value);
    mano_recording_event_destroy(&value);
}

void mano_recorder_capture_item(mano_recorder_t *recorder,
                                const mano_message_item_event_t *event) {
    if (recorder == NULL || event == NULL ||
        mano_recorder_finishing(recorder)) {
        return;
    }

    mano_recording_event_t value = {0};
    value.time_ms = mano_recorder_ticks(recorder);
    value.kind = MANO_EVENT_KIND_ITEM;
    mano_recording_item_event_t *dst = &value.item;
    dst->actor = event->actor;
    dst->item = event->item;
    dst->target = event->target;
    dst->scene = event->scene;
    dst->image_size = event->image_size;
    dst->kind = event->kind;
    dst->found = event->found;
    dst->has_image = event->has_image;
    dst->view = event->view;
    memcpy(dst->image_hash, event->image_hash, sizeof(dst->image_hash));
    memcpy(dst->item_name, event->item_name, sizeof(dst->item_name));

    memcpy(dst->item_description, event->item_description,
           sizeof(dst->item_description));

    memcpy(dst->actor_name, event->actor_name, sizeof(dst->actor_name));
    memcpy(dst->target_name, event->target_name, sizeof(dst->target_name));

    memcpy(dst->actor_nickname, event->actor_nickname,
           sizeof(dst->actor_nickname));

    mano_capture_journal_push(mano_recorder_journal(recorder), &value);

    if (event->has_image != 0U) {
        capture_queue_item_image(recorder, event->image_hash);
    }
}
