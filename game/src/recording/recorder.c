#include "manotete/game/recording/recorder.h"

#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/game/data/store.h"
#include "manotete/game/recording/asset_copy_builder.h"
#include "manotete/game/recording/capture_journal.h"
#include "manotete/game/recording/definition.h"
#include "manotete/game/recording/journal.h"
#include "manotete/game/recording/manifest.h"
#include "manotete/game/recording/paths.h"
#include "manotete/game/recording/recorder_assets.h"
#include "manotete/game/recording/recorder_shared.h"
#include "manotete/game/recording/recording_text.h"

#define MANO_RECORDER_WORKER_COUNT 2
#define MANO_RECORDER_SHUTDOWN_WAIT_MS 30000U

typedef struct mano_recorder_claim_job {
    mano_activity_claim_t claim;
    bool drop;
} mano_recorder_claim_job_t;

typedef struct mano_recorder_asset_job {
    char *directory;
    char *source;
    char *rel;
} mano_recorder_asset_job_t;

struct mano_recorder {
    mano_game_t *game;
    mano_session_t *session;
    char *directory;
    char *events_path;
    mano_manifest_t meta;
    uint64_t start_ticks;
    mano_activity_claim_t claim;
    SDL_Mutex *failure_mutex;
    atomic_bool finishing;
    atomic_bool failed;
    mano_capture_journal_t *journal;
    mano_recorder_capture_t *capture;
};

char *mano_recorder_copy_text(const char *text, size_t size) {
    if (text == NULL || size == 0U) {
        return NULL;
    }

    return mano_recording_text_copy(text, size).text;
}

bool mano_recorder_string_set_add(mano_recorder_string_set_t *set,
                                  const char *text, size_t size) {
    if (text == NULL || size == 0U) {
        return false;
    }

    for (size_t i = 0U; i < set->count; ++i) {
        if (strlen(set->items[i]) == size &&
            memcmp(set->items[i], text, size) == 0) {
            return false;
        }
    }

    char *copy = mano_recorder_copy_text(text, size);

    if (copy == NULL) {
        return false;
    }

    if (set->count == set->capacity) {
        size_t next = set->capacity == 0U ? 8U : set->capacity * 2U;
        char **items = realloc(set->items, next * sizeof(*items));

        if (items == NULL) {
            free(copy);
            return false;
        }

        set->items = items;
        set->capacity = next;
    }

    set->items[set->count++] = copy;
    return true;
}

void mano_recorder_string_set_destroy(mano_recorder_string_set_t *set) {
    for (size_t i = 0U; i < set->count; ++i) {
        free(set->items[i]);
    }

    free(set->items);
    memset(set, 0, sizeof(*set));
}

void mano_recorder_report_failure(void *context, const char *reason,
                                  size_t reason_size) {
    mano_recorder_t *recorder = context;
    char *copy = mano_recorder_copy_text(reason, reason_size);
    SDL_LockMutex(recorder->failure_mutex);
    bool first = !atomic_load(&recorder->failed);

    if (first) {
        atomic_store(&recorder->failed, true);
    }

    SDL_UnlockMutex(recorder->failure_mutex);

    if (first) {
        mano_log_message_args(MANO_LOG_LEVEL_ERROR, "logRecordingFailed",
                              copy != NULL ? copy : "");
    }

    free(copy);
}

static bool recorder_any_failure(void *context) {
    mano_recorder_t *recorder = context;
    return atomic_load(&recorder->failed);
}

uint64_t mano_recorder_ticks(const mano_recorder_t *recorder) {
    return (uint64_t)SDL_GetTicks() - recorder->start_ticks;
}

uint64_t mano_recorder_start_ticks(const mano_recorder_t *recorder) {
    return recorder == NULL ? 0U : recorder->start_ticks;
}

mano_capture_journal_t *mano_recorder_journal(mano_recorder_t *recorder) {
    return recorder == NULL ? NULL : recorder->journal;
}

mano_session_t *mano_recorder_session(mano_recorder_t *recorder) {
    return recorder == NULL ? NULL : recorder->session;
}

bool mano_recorder_finishing(mano_recorder_t *recorder) {
    return recorder != NULL && atomic_load(&recorder->finishing);
}

mano_recorder_capture_t *
mano_recorder_capture_state(mano_recorder_t *recorder) {
    return recorder == NULL ? NULL : recorder->capture;
}

static void recorder_claim_run(void *context) {
    mano_recorder_claim_job_t *job = context;

    if (job->drop) {
        mano_drop_activity_lock(&job->claim);
    } else {
        mano_write_activity_lock(&job->claim);
    }

    mano_activity_claim_destroy(&job->claim);
    free(job);
}

static bool recorder_submit_claim(mano_recorder_t *recorder, bool drop) {
    mano_recorder_claim_job_t *job = calloc(1U, sizeof(*job));

    if (job == NULL) {
        return false;
    }

    job->claim = recorder->claim;

    job->claim.lock_path = mano_recorder_copy_text(
        recorder->claim.lock_path, strlen(recorder->claim.lock_path));

    job->drop = drop;

    if (job->claim.lock_path == NULL) {
        free(job);
        return false;
    }

    mano_capture_work_t work = {
        .run = recorder_claim_run,
        .discard = NULL,
        .context = job,
    };

    if (!mano_capture_journal_submit(recorder->journal, work)) {
        mano_activity_claim_destroy(&job->claim);
        free(job);
        return false;
    }

    return true;
}

static void recorder_asset_run(void *context) {
    mano_recorder_asset_job_t *job = context;

    mano_asset_copy_t copy = {
        .source = job->source,
        .rel = job->rel,
    };

    mano_recorder_assets_copy_asset(job->directory, strlen(job->directory),
                                    &copy);
}

static void recorder_asset_discard(void *context) {
    mano_recorder_asset_job_t *job = context;
    free(job->directory);
    free(job->source);
    free(job->rel);
    free(job);
}

void mano_recorder_queue_assets(mano_recorder_t *recorder,
                                const mano_asset_copy_list_t *copies) {
    for (size_t i = 0U; i < copies->count; ++i) {
        const mano_asset_copy_t *copy = &copies->items[i];

        if (copy->source == NULL || copy->rel == NULL) {
            continue;
        }

        mano_recorder_asset_job_t *job = calloc(1U, sizeof(*job));

        if (job == NULL) {
            continue;
        }

        job->directory = mano_recorder_copy_text(recorder->directory,
                                                 strlen(recorder->directory));

        job->source =
            mano_recorder_copy_text(copy->source, strlen(copy->source));

        job->rel = mano_recorder_copy_text(copy->rel, strlen(copy->rel));

        if (job->directory == NULL || job->source == NULL || job->rel == NULL) {
            recorder_asset_discard(job);
            continue;
        }

        mano_capture_work_t work = {
            .run = recorder_asset_run,
            .discard = recorder_asset_discard,
            .context = job,
        };

        if (!mano_capture_journal_submit(recorder->journal, work)) {
            recorder_asset_discard(job);
        }
    }
}

void mano_recorder_record_character(mano_recorder_t *recorder,
                                    const mano_session_context_t *context,
                                    const mano_play_player_t *member) {
    if (context == NULL || member == NULL || !member->character.loaded ||
        member->character.id == NULL || member->character.id[0] == '\0') {
        return;
    }

    if (!mano_recorder_capture_mark_character(recorder->capture,
                                              member->character.id,
                                              strlen(member->character.id))) {
        return;
    }

    mano_character_assets_t assets = {0};

    if (mano_recorder_assets_build_character_assets(context, &member->character,
                                                    member->info.resource_owner,
                                                    &assets)) {
        (void)mano_capture_journal_append_character(recorder->journal,
                                                    &assets.definition);

        mano_recorder_queue_assets(recorder, &assets.copies);
    }

    mano_character_assets_destroy(&assets);
}

static void recorder_claim_directory(mano_recorder_t *recorder,
                                     const char *user_dir, size_t user_dir_size,
                                     const mano_session_context_t *context,
                                     int64_t wall_ms) {
    char *root = mano_recordings_root(user_dir, user_dir_size).text;

    char *room = context != NULL && context->room != NULL &&
                         context->room->room_name != NULL
                     ? context->room->room_name
                     : "";

    char *map = context != NULL && context->room != NULL &&
                        context->room->map_name != NULL
                    ? context->room->map_name
                    : "";

    mano_recording_labels_t labels = {
        .room = room,
        .room_size = strlen(room),
        .map = map,
        .map_size = strlen(map),
    };

    char *base = mano_recording_name(labels, wall_ms).text;

    char *name = root != NULL && base != NULL
                     ? mano_claim_recording_directory(root, strlen(root), base,
                                                      strlen(base))
                           .text
                     : NULL;

    if (name == NULL || name[0] == '\0') {
        free(name);
        char *token = malloc(9U);

        name = base != NULL && token != NULL
                   ? malloc(strlen(base) + 1U + 8U + 1U)
                   : NULL;

        if (name != NULL && token != NULL) {
            uint64_t rnd =
                (uint64_t)SDL_GetTicks() ^ (uint64_t)(uintptr_t)recorder;

            for (int i = 0; i < 8; ++i) {
                static const char alphabet[] =
                    "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";

                token[i] = alphabet[(rnd >> (i * 4)) % 36U];
            }

            token[8] = '\0';
            const size_t base_size = strlen(base);
            memcpy(name, base, base_size);
            name[base_size] = '.';
            memcpy(name + base_size + 1U, token, 9U);
        }

        free(token);

        mano_recorder_report_failure(recorder, "errFileOperation",
                                     sizeof("errFileOperation") - 1U);
    }

    free(root);
    free(base);

    recorder->directory =
        root != NULL && name != NULL
            ? mano_file_join(root, strlen(root), name, strlen(name)).text
            : NULL;

    free(name);

    if (recorder->directory == NULL) {
        return;
    }

    recorder->events_path =
        mano_file_join(recorder->directory, strlen(recorder->directory),
                       MANO_RECORDING_EVENTS_NAME,
                       sizeof(MANO_RECORDING_EVENTS_NAME) - 1U)
            .text;

    char *assets =
        mano_file_join(recorder->directory, strlen(recorder->directory),
                       MANO_RECORDING_ASSETS_NAME,
                       sizeof(MANO_RECORDING_ASSETS_NAME) - 1U)
            .text;

    char *voices =
        mano_file_join(recorder->directory, strlen(recorder->directory),
                       MANO_RECORDING_VOICES_NAME,
                       sizeof(MANO_RECORDING_VOICES_NAME) - 1U)
            .text;

    if (assets != NULL) {
        (void)mano_file_io_make_dir(assets, strlen(assets));
        free(assets);
    }

    if (voices != NULL) {
        (void)mano_file_io_make_dir(voices, strlen(voices));
        free(voices);
    }

    mano_manifest_destroy(&recorder->meta);

    recorder->meta = (mano_manifest_t){
        .format_version = MANO_RECORDING_FORMAT_VERSION,
        .protocol_version = (int)MANO_PROTOCOL_VERSION,
        .name = mano_recorder_copy_text(recorder->directory,
                                        strlen(recorder->directory)),
        .room_name =
            context != NULL && context->room != NULL
                ? mano_recorder_copy_text(context->room->room_name,
                                          strlen(context->room->room_name))
                : NULL,
        .start_ms = wall_ms,
        .voice_synthesis = context != NULL && context->room != NULL
                               ? context->room->voice_synthesis
                               : false,
    };
}

static void recorder_record_map(mano_recorder_t *recorder,
                                const mano_session_context_t *context) {
    mano_map_assets_t recorded = {0};
    mano_map_assets_init(&recorded);

    if (mano_recorder_assets_build_map_assets(context, &recorded)) {
        recorder->meta.map_id = mano_recorder_copy_text(
            recorded.definition.id, strlen(recorded.definition.id));

        recorder->meta.map_name = mano_recorder_copy_text(
            recorded.definition.name, strlen(recorded.definition.name));

        recorder->meta.thumbnail =
            mano_recorder_copy_text(recorded.definition.thumbnail,
                                    strlen(recorded.definition.thumbnail));

        char *error = NULL;

        if (!mano_definition_write_map(recorder->directory,
                                       strlen(recorder->directory),
                                       &recorded.definition, &error)) {
            mano_recorder_report_failure(
                recorder, error != NULL ? error : "packageErrorSave",
                strlen(error != NULL ? error : "packageErrorSave"));

            free(error);
        }

        mano_recorder_queue_assets(recorder, &recorded.copies);
    }

    mano_map_assets_destroy(&recorded);

    mano_recording_text_list_t empty = {0};

    if (recorder->events_path != NULL &&
        !mano_journal_append_events(recorder->events_path,
                                    strlen(recorder->events_path), &empty)) {
        mano_recorder_report_failure(recorder, "errSaveFailed",
                                     sizeof("errSaveFailed") - 1U);
    }

    char *error = NULL;

    if (!mano_manifest_write(recorder->directory, strlen(recorder->directory),
                             &recorder->meta, &error)) {
        const char *reason = error != NULL ? error : "packageErrorSave";
        mano_recorder_report_failure(recorder, reason, strlen(reason));
        free(error);
    }
}

static void recorder_seed_room(mano_recorder_t *recorder) {
    const mano_session_context_t *context =
        recorder->session != NULL ? mano_session_context(recorder->session)
                                  : NULL;

    if (context == NULL) {
        return;
    }

    mano_recording_event_t value = {0};
    value.kind = MANO_EVENT_KIND_ROOM;
    mano_recorder_assets_initial_room_state(context, &value.room);
    mano_capture_journal_push_seed(recorder->journal, &value);

    if (context->global_music_index != MANO_RECORDING_NO_MUSIC_INDEX) {
        value = (mano_recording_event_t){0};
        value.kind = MANO_EVENT_KIND_MUSIC;
        value.music.index = context->global_music_index;
        mano_capture_journal_push_seed(recorder->journal, &value);

        mano_recorder_capture_seed_music(recorder->capture,
                                         context->global_music_index);
    }
}

mano_recorder_t *mano_recorder_create(mano_game_t *game,
                                      mano_session_t *session) {
    if (game == NULL || mano_game_data(game) == NULL) {
        return NULL;
    }

    mano_recorder_t *recorder = calloc(1U, sizeof(*recorder));

    if (recorder == NULL) {
        return NULL;
    }

    recorder->capture = mano_recorder_capture_create();

    if (recorder->capture == NULL) {
        free(recorder);
        return NULL;
    }

    recorder->game = game;
    recorder->session = session;
    recorder->start_ticks = (uint64_t)SDL_GetTicks();
    recorder->failure_mutex = SDL_CreateMutex();
    atomic_init(&recorder->finishing, false);
    atomic_init(&recorder->failed, false);

    if (recorder->failure_mutex == NULL) {
        mano_recorder_capture_destroy(recorder->capture);
        free(recorder);
        return NULL;
    }

    mano_manifest_init(&recorder->meta);

    const mano_session_context_t *context =
        session != NULL ? mano_session_context(session) : NULL;

    int64_t wall_ms = mano_wall_clock_ms();

    recorder_claim_directory(
        recorder, mano_store_user_dir(mano_game_data(game)),
        strlen(mano_store_user_dir(mano_game_data(game))), context, wall_ms);

    recorder_record_map(recorder, context);

    mano_journal_setup_t setup = {
        .start_ticks = recorder->start_ticks,
        .worker_count = MANO_RECORDER_WORKER_COUNT,
        .report_failure = mano_recorder_report_failure,
        .failed = recorder_any_failure,
        .context = recorder,
    };

    setup.directory = mano_recorder_copy_text(recorder->directory,
                                              strlen(recorder->directory));

    setup.events_path = mano_recorder_copy_text(recorder->events_path,
                                                strlen(recorder->events_path));

    (void)mano_manifest_clone(&setup.meta, &recorder->meta);
    recorder->journal = mano_capture_journal_create(&setup);

    if (recorder->journal == NULL) {
        mano_recorder_report_failure(recorder, "errFileOperation",
                                     sizeof("errFileOperation") - 1U);

        return recorder;
    }

    recorder->claim = mano_take_activity_claim(recorder->directory,
                                               strlen(recorder->directory),
                                               recorder->start_ticks);

    (void)recorder_submit_claim(recorder, false);

    if (context != NULL && context->room != NULL) {
        for (size_t i = 0U; i < context->room->players.count; ++i) {
            mano_recorder_record_character(recorder, context,
                                           &context->room->players.items[i]);
        }
    }

    recorder_seed_room(recorder);
    return recorder;
}

void mano_recorder_destroy(mano_recorder_t *recorder) {
    if (recorder == NULL) {
        return;
    }

    if (!mano_capture_journal_finished(recorder->journal)) {
        mano_recorder_finish(recorder);

        (void)mano_capture_journal_wait_finished(
            recorder->journal, MANO_RECORDER_SHUTDOWN_WAIT_MS);
    }

    mano_capture_journal_destroy(recorder->journal);
    mano_recorder_capture_destroy(recorder->capture);
    mano_activity_claim_destroy(&recorder->claim);

    if (recorder->failure_mutex != NULL) {
        SDL_DestroyMutex(recorder->failure_mutex);
    }

    mano_manifest_destroy(&recorder->meta);
    free(recorder->events_path);
    free(recorder->directory);
    free(recorder);
}

void mano_recorder_update(mano_recorder_t *recorder) {
    if (recorder == NULL || atomic_load(&recorder->finishing)) {
        return;
    }

    uint64_t now = (uint64_t)SDL_GetTicks();

    if (mano_activity_beat_due(&recorder->claim, now)) {
        (void)recorder_submit_claim(recorder, false);
    }

    mano_recorder_capture_retry_item_images(recorder);
    mano_capture_journal_update(recorder->journal, now);
}

void mano_recorder_finish(mano_recorder_t *recorder) {
    if (recorder == NULL || atomic_exchange(&recorder->finishing, true)) {
        return;
    }

    mano_capture_journal_finish(recorder->journal, mano_wall_clock_ms(),
                                (uint64_t)SDL_GetTicks() -
                                    recorder->start_ticks);

    (void)recorder_submit_claim(recorder, true);
}

bool mano_recorder_finished(const mano_recorder_t *recorder) {
    return recorder != NULL && mano_capture_journal_finished(recorder->journal);
}

bool mano_recorder_failed(const mano_recorder_t *recorder) {
    return recorder != NULL && atomic_load(&recorder->failed);
}

const char *mano_recorder_directory(const mano_recorder_t *recorder) {
    return recorder != NULL && recorder->directory != NULL ? recorder->directory
                                                           : "";
}
