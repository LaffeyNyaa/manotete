#include "manotete/game/recording/playback.h"

#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/task_pool.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/item/item.h"
#include "manotete/game/play/music.h"
#include "manotete/game/play/presentation.h"
#include "manotete/game/play/replay_driver.h"
#include "manotete/game/play/room.h"
#include "manotete/game/play/voice_rules.h"
#include "manotete/game/recording/definition.h"
#include "manotete/game/recording/manifest.h"
#include "manotete/game/recording/paths.h"
#include "manotete/game/recording/playback_audio.h"
#include "manotete/game/recording/playback_derive.h"
#include "manotete/game/recording/recording_text.h"
#include "manotete/game/recording/replay_state.h"
#include "manotete/game/recording/replay_state_helpers.h"

#define MANO_PLAYBACK_MAX_FRAME_DELTA 0.25
#define MANO_PLAYBACK_NO_MUSIC_INDEX UINT32_MAX
#define MANO_PLAYBACK_REVEAL_NS (400ULL * 1000ULL * 1000ULL)
#define MANO_PLAYBACK_MUSIC_UNPROBED 0
#define MANO_PLAYBACK_MUSIC_PROBING 1
#define MANO_PLAYBACK_MUSIC_DECODABLE 2
#define MANO_PLAYBACK_MUSIC_UNUSABLE 3

typedef struct mano_playback_work {
    void (*run)(void *context);
    void *context;
} mano_playback_work_t;

struct mano_playback {
    mano_game_t *game;
    char *directory;
    char *error;
    char *label;
    mano_activity_claim_t claim;

    mano_task_pool_t *workers;
    mano_replay_derive_sink_t *sink;
    mano_playback_audio_t *voices;
    mano_play_music_director_t *music;
    mano_play_replay_driver_t driver;

    mano_playback_status_t state;
    const mano_replay_source_t *source;
    bool reveal_enabled;
    bool reveal_done;
    bool started;
    uint64_t reveal_start_ns;
    atomic_int music_probe;
    mano_manifest_t meta;
    uint64_t duration_ms;
    mano_play_room_t room;
    mano_replay_cursor_t cursor;
    bool has_camera_scene;
    int camera_scene;
    double position;
    double consistent_position;
    bool paused;
    bool ended;
    bool resume_on_unpause;
    uint64_t last_ns;

    uint64_t request_serial;
    bool derive_running;
    bool derive_pending;
    uint64_t requested_time;
    bool requested_has_camera;
    int requested_camera;

    bool legacy_music;
    uint32_t synced_music_index;
    bool synced_has_camera;
    int synced_camera;
    bool music_sync_valid;
    bool music_sync_deferred;
    bool music_playing_last;
};

static uint64_t playback_position_ms(const mano_playback_t *playback) {
    return (uint64_t)(playback->position * 1000.0);
}

static bool playback_submit(mano_playback_t *playback,
                            mano_playback_work_t work) {
    mano_task_pool_job_t job = {
        .run = work.run,
        .context = work.context,
    };

    return mano_task_pool_submit(playback->workers, job,
                                 (mano_task_pool_job_t){0}) == MANO_OK;
}

typedef struct mano_playback_claim_job {
    const mano_activity_claim_t *claim;
    bool drop;
} mano_playback_claim_job_t;

static void playback_claim_run(void *context) {
    mano_playback_claim_job_t *job = context;

    if (job->drop) {
        mano_drop_activity_lock(job->claim);
    } else {
        mano_write_activity_lock(job->claim);
    }

    free(job);
}

static void playback_submit_claim(mano_playback_t *playback, bool drop) {
    mano_playback_claim_job_t *job = calloc(1U, sizeof(*job));

    if (job == NULL) {
        return;
    }

    job->claim = &playback->claim;
    job->drop = drop;

    if (!playback_submit(playback,
                         (mano_playback_work_t){.run = playback_claim_run,
                                                .context = job})) {
        free(job);
    }
}

static void playback_apply_listener(mano_playback_t *playback) {
    mano_audio_t *audio = mano_game_audio(playback->game);

    if (audio == NULL) {
        return;
    }

    float origin[3] = {0.0F, 0.0F, 0.0F};
    mano_voice_listener_t listener = {0};

    if (playback->has_camera_scene &&
        (size_t)playback->camera_scene < playback->room.map.scenes.count) {
        const mano_play_scene_t *scene =
            &playback->room.map.scenes.items[playback->camera_scene];

        mano_play_voice_context_t context = {
            .has_scene = true,
            .scene = playback->camera_scene,
            .indoor_echo = scene->indoor_echo,
        };

        memcpy(listener.position, scene->position, sizeof(listener.position));
        listener.yaw = scene->yaw;
        listener.context = mano_play_pack_voice_context(&context);
    } else {
        memcpy(listener.position, origin, sizeof(listener.position));

        listener.context =
            mano_play_pack_voice_context(&(mano_play_voice_context_t){0});
    }

    mano_audio_set_listener(audio, &listener);
}

static void playback_sync_music(mano_playback_t *playback, uint32_t index,
                                bool forced) {
    mano_audio_t *audio = mano_game_audio(playback->game);

    if (audio == NULL || playback->music == NULL) {
        return;
    }

    mano_screen_router_t *router = mano_game_screens(playback->game);

    if (router != NULL && mano_screen_router_transition_pending(router)) {
        playback->music_playing_last = mano_audio_music_active(audio);
        playback->music_sync_deferred = true;
        return;
    }

    bool active = mano_audio_music_active(audio);
    bool music_ended = playback->music_playing_last && !active;
    playback->music_playing_last = active;

    if (!forced && !playback->music_sync_deferred &&
        playback->music_sync_valid && index == playback->synced_music_index &&
        playback->has_camera_scene == playback->synced_has_camera &&
        (!playback->has_camera_scene ||
         playback->camera_scene == playback->synced_camera) &&
        !music_ended) {
        return;
    }

    playback->music_sync_deferred = false;
    playback->music_sync_valid = true;
    playback->synced_music_index = index;
    playback->synced_has_camera = playback->has_camera_scene;
    playback->synced_camera = playback->camera_scene;

    uint32_t wanted =
        playback->legacy_music ? MANO_PLAYBACK_NO_MUSIC_INDEX : index;

    (void)mano_play_music_director_update(
        playback->music, &playback->room.map, playback->has_camera_scene,
        playback->camera_scene, audio, wanted, false);

    playback->music_playing_last = mano_audio_music_active(audio);
}

static void playback_prefetch_assets(mano_playback_t *playback) {
    mano_asset_cache_t *assets = mano_game_assets(playback->game);

    if (assets == NULL) {
        return;
    }

    if (playback->room.map.thumbnail != NULL) {
        mano_asset_cache_prefetch(assets, playback->room.map.thumbnail,
                                  strlen(playback->room.map.thumbnail));
    }

    for (size_t i = 0U; i < playback->room.map.scenes.count; ++i) {
        const char *image = playback->room.map.scenes.items[i].image;

        if (image != NULL) {
            mano_asset_cache_prefetch(assets, image, strlen(image));
        }
    }

    if (playback->source == NULL) {
        return;
    }

    for (size_t i = 0U; i < playback->source->character_count; ++i) {
        const mano_play_character_t *c = &playback->source->characters[i];

        for (size_t j = 0U; j < c->expressions.count; ++j) {
            const char *path = c->expressions.items[j].sprite;

            if (path != NULL) {
                mano_asset_cache_prefetch(assets, path, strlen(path));
            }
        }
    }

    for (size_t i = 0U; i < playback->source->available_item_image_count; ++i) {
        mano_sha256_digest_t digest = {0};

        memcpy(digest.bytes, playback->source->available_item_images[i],
               sizeof(digest.bytes));

        char *rel = mano_item_image_rel(digest).text;

        if (rel != NULL) {
            char *path = mano_definition_asset_path(playback->directory,
                                                    strlen(playback->directory),
                                                    rel, strlen(rel))
                             .text;

            if (path != NULL) {
                mano_asset_cache_prefetch(assets, path, strlen(path));
                free(path);
            }

            free(rel);
        }
    }
}

static void playback_request_derive(mano_playback_t *playback,
                                    uint64_t time_ms) {
    playback->requested_time = time_ms;
    playback->requested_has_camera = playback->has_camera_scene;
    playback->requested_camera = playback->camera_scene;
    playback->derive_pending = true;
    ++playback->request_serial;
}

typedef struct mano_playback_derive_job {
    mano_replay_derive_sink_t *sink;
    const mano_replay_source_t *source;
    mano_derive_request_t request;
} mano_playback_derive_job_t;

static void playback_derive_run(void *context) {
    mano_playback_derive_job_t *job = context;
    mano_playback_derive_derive(job->sink, job->source, &job->request);
    free(job);
}

static void playback_pump_derive(mano_playback_t *playback) {
    if (playback->derive_running || !playback->derive_pending ||
        playback->source == NULL) {
        return;
    }

    playback->derive_pending = false;
    playback->derive_running = true;
    mano_playback_derive_job_t *job = calloc(1U, sizeof(*job));

    if (job == NULL) {
        playback->derive_running = false;
        playback->derive_pending = true;
        return;
    }

    job->sink = playback->sink;
    job->source = playback->source;

    job->request = (mano_derive_request_t){
        .serial = playback->request_serial,
        .has_camera_scene = playback->requested_has_camera,
        .camera_scene = playback->requested_camera,
        .voice_synthesis = playback->meta.voice_synthesis,
        .position =
            {
                .time_ms = playback->requested_time,
                .history_revision_seed = playback->room.next_history_revision,
            },
    };

    if (!playback_submit(playback,
                         (mano_playback_work_t){.run = playback_derive_run,
                                                .context = job})) {
        playback->derive_running = false;
        playback->derive_pending = true;
        free(job);
    }
}

static void playback_adopt_room(mano_playback_t *playback,
                                mano_replay_derive_result_t *result,
                                uint64_t playhead_ms, bool initial) {
    mano_play_room_destroy(&playback->room);
    playback->room = result->room;
    memset(&result->room, 0, sizeof(result->room));
    playback->room.voice_synthesis = playback->meta.voice_synthesis;
    playback->cursor = result->cursor;
    playback->has_camera_scene = playback->room.has_listener_scene;
    playback->camera_scene = playback->room.listener_scene;

    if (initial) {
        playback_apply_listener(playback);
        playback_prefetch_assets(playback);
    }

    mano_play_room_update_sprite_targets(&playback->room);

    for (size_t i = 0U; i < playback->room.players.count; ++i) {
        mano_play_player_t *member = &playback->room.players.items[i];
        member->alpha = member->target_alpha;
        member->x = member->target_x;
        member->x_velocity = 0.0F;
        member->expression_fade = 1.0F;
        member->has_previous_expression = false;
    }

    if (initial) {
        mano_playback_audio_attach(playback->voices, playback->source);
    }

    if (!playback->paused) {
        playback_sync_music(playback, playback->room.global_music_index, true);

        mano_playback_audio_resume(playback->voices, &playback->room,
                                   playhead_ms, result->voices,
                                   result->voice_count);
    } else {
        playback->resume_on_unpause = true;
    }
}

static void playback_accept_initial(mano_playback_t *playback,
                                    mano_replay_derive_result_t *result) {
    if (!result->ok) {
        playback->state = MANO_PLAYBACK_FAILED;
        free(playback->error);

        playback->error = result->error[0] != '\0'
                              ? result->error
                              : mano_recording_text_localized(
                                    "recordingErrorCorrupt",
                                    sizeof("recordingErrorCorrupt") - 1U)
                                    .text;

        result->error = NULL;
        return;
    }

    playback->source = result->source;
    result->source = NULL;
    mano_manifest_destroy(&playback->meta);
    playback->meta = result->meta;
    memset(&result->meta, 0, sizeof(result->meta));
    free(playback->label);
    playback->label = mano_playback_derive_compose_room_label(&playback->meta);
    playback->duration_ms = playback->source->duration_ms;

    playback->legacy_music =
        !mano_playback_derive_has_music_events(playback->source);

    playback->position = 0.0;
    playback->consistent_position = 0.0;
    playback->ended = false;
    playback->last_ns = SDL_GetTicksNS();
    playback->state = MANO_PLAYBACK_READY;
    playback_adopt_room(playback, result, 0U, true);
}

static void playback_accept_derive(mano_playback_t *playback,
                                   mano_replay_derive_result_t *result) {
    if (result->initial) {
        playback_accept_initial(playback, result);
        return;
    }

    playback->derive_running = false;

    if (result->serial != playback->request_serial) {
        playback_pump_derive(playback);
        return;
    }

    if (!result->ok) {
        playback->position = playback->consistent_position;

        playback->ended =
            playback_position_ms(playback) >= playback->duration_ms;

        const char *detail = result->detail[0] != '\0'
                                 ? result->detail
                                 : "recordingErrorCorrupt";

        mano_log_message_args(MANO_LOG_LEVEL_WARNING, "logRecordingLoadFailed",
                              playback->directory, detail);

        playback_pump_derive(playback);
        return;
    }

    playback->position = (double)result->time_ms / 1000.0;
    playback->consistent_position = playback->position;
    playback->ended = playback_position_ms(playback) >= playback->duration_ms;

    if (playback->room.notice_generation < result->room.notice_generation) {
        result->room.notice_generation = playback->room.notice_generation;
    }

    playback_adopt_room(playback, result, result->time_ms, false);
    playback_pump_derive(playback);
}

typedef struct mano_playback_load_job {
    mano_replay_derive_sink_t *sink;
    char *directory;
    uint64_t revision_seed;
} mano_playback_load_job_t;

static void playback_load_run(void *context) {
    mano_playback_load_job_t *job = context;

    mano_playback_derive_load(job->sink, job->directory, strlen(job->directory),
                              job->revision_seed);

    free(job->directory);
    free(job);
}

void mano_playback_update(mano_playback_t *playback) {
    if (playback == NULL) {
        return;
    }

    uint64_t now = SDL_GetTicksNS();
    mano_replay_derive_result_list_t results = {0};
    mano_replay_derive_sink_take(playback->sink, &results);

    while (mano_task_pool_poll(playback->workers)) {
    }

    if (mano_activity_beat_due(&playback->claim, (uint64_t)SDL_GetTicks())) {
        playback_submit_claim(playback, false);
    }

    for (size_t i = 0U; i < results.count; ++i) {
        playback_accept_derive(playback, &results.items[i]);
    }

    mano_replay_derive_result_list_destroy(&results);
    playback_pump_derive(playback);

    if (playback->state != MANO_PLAYBACK_READY || playback->paused ||
        playback->derive_running || playback->derive_pending) {
        mano_playback_audio_pump_history(playback->voices,
                                         (uint64_t)SDL_GetTicks());

        playback->last_ns = now;
        return;
    }

    // The reveal gate keeps the picture black while the first texture, music
    // and voice window are still decoding; the clock only starts after the
    // fade covers the decode hiccup, so playback never begins on a frame
    // that is not fully loaded.
    if (playback->reveal_enabled && playback->reveal_start_ns == 0U) {
        if (mano_playback_busy(playback) ||
            mano_playback_audio_busy(playback->voices)) {
            playback->last_ns = now;
            return;
        }

        playback->reveal_start_ns = now;
    }

    if (playback->reveal_enabled &&
        now - playback->reveal_start_ns < MANO_PLAYBACK_REVEAL_NS) {
        mano_playback_audio_pump_history(playback->voices,
                                         (uint64_t)SDL_GetTicks());

        playback->last_ns = now;
        return;
    }

    playback->reveal_done = true;

    double delta = playback->last_ns == 0U
                       ? 0.0
                       : (double)(now - playback->last_ns) / 1.0e9;

    playback->last_ns = now;

    if (delta < 0.0) {
        delta = 0.0;
    }

    if (delta > MANO_PLAYBACK_MAX_FRAME_DELTA) {
        delta = MANO_PLAYBACK_MAX_FRAME_DELTA;
    }

    uint64_t target = playback->duration_ms;

    if (!playback->ended) {
        playback->position += delta;
        double recording = (double)playback->duration_ms / 1000.0;

        if (playback->position >= recording) {
            playback->position = recording;
            playback->ended = true;
        }

        target = playback_position_ms(playback) > playback->duration_ms
                     ? playback->duration_ms
                     : playback_position_ms(playback);

        mano_replay_state_apply_events_up_to(&playback->room, playback->source,
                                             target, &playback->cursor);

        playback->consistent_position = playback->position;
        playback_sync_music(playback, playback->room.global_music_index, false);
    }

    mano_playback_audio_update(playback->voices, &playback->room, target);
    mano_play_room_update_sprite_targets(&playback->room);
    mano_play_room_update_animations(&playback->room, (float)delta);
}

static void playback_seek_to(mano_playback_t *playback, double seconds) {
    if (playback->state != MANO_PLAYBACK_READY || playback->source == NULL) {
        return;
    }

    mano_seek_target_t target = {
        .seconds = seconds,
        .duration_ms = playback->duration_ms,
    };

    uint64_t time_ms = mano_replay_state_seek_time_ms(&target);
    playback->position = (double)time_ms / 1000.0;
    playback->ended = false;

    playback_sync_music(
        playback, mano_replay_state_music_index_at(playback->source, time_ms),
        true);

    mano_playback_audio_stop(playback->voices);
    playback_request_derive(playback, time_ms);
    playback_pump_derive(playback);
}

static void playback_set_camera(mano_playback_t *playback, bool has_scene,
                                int scene) {
    if (playback->state != MANO_PLAYBACK_READY || playback->source == NULL) {
        if (playback->state == MANO_PLAYBACK_LOADING && has_scene) {
            atomic_store(&playback->sink->camera, scene);
        }

        return;
    }

    if (!has_scene || scene < 0 ||
        (size_t)scene >= playback->room.map.scenes.count ||
        (playback->has_camera_scene && playback->camera_scene == scene)) {
        return;
    }

    playback->has_camera_scene = true;
    playback->camera_scene = scene;
    playback->room.has_listener_scene = true;
    playback->room.listener_scene = scene;
    playback_apply_listener(playback);

    playback_sync_music(playback,
                        mano_replay_state_music_index_at(
                            playback->source, playback_position_ms(playback)),
                        true);

    mano_playback_audio_stop(playback->voices);
    playback_request_derive(playback, playback_position_ms(playback));
    playback_pump_derive(playback);
}

static void playback_set_paused(mano_playback_t *playback, bool value) {
    if (playback->paused == value) {
        return;
    }

    playback->paused = value;
    playback->last_ns = SDL_GetTicksNS();
    mano_audio_t *audio = mano_game_audio(playback->game);

    if (value) {
        mano_playback_audio_stop(playback->voices);

        if (audio != NULL && playback->music != NULL) {
            mano_play_music_director_stop(playback->music, audio);
        }

        return;
    }

    bool resume = playback->resume_on_unpause;
    playback->resume_on_unpause = false;

    if (playback->state == MANO_PLAYBACK_READY && !playback->ended) {
        playback_sync_music(playback, playback->room.global_music_index, true);

        if (resume && !playback->derive_running && !playback->derive_pending) {
            uint64_t now = playback_position_ms(playback);
            size_t voices = 0U;

            size_t *indices = mano_replay_state_voices_at(
                playback->source->events, playback->source->event_count, now,
                &voices);

            mano_playback_audio_resume(playback->voices, &playback->room, now,
                                       indices, voices);

            free(indices);
        }
    }
}

mano_playback_t *mano_playback_create(mano_game_t *game, const char *directory,
                                      size_t directory_size) {
    if (game == NULL || directory == NULL) {
        return NULL;
    }

    mano_playback_t *playback = calloc(1U, sizeof(*playback));

    if (playback == NULL) {
        return NULL;
    }

    playback->game = game;
    playback->directory = malloc(directory_size + 1U);

    if (playback->directory == NULL) {
        free(playback);
        return NULL;
    }

    memcpy(playback->directory, directory, directory_size);
    playback->directory[directory_size] = '\0';
    playback->state = MANO_PLAYBACK_LOADING;
    playback->synced_music_index = MANO_PLAYBACK_NO_MUSIC_INDEX;
    mano_manifest_init(&playback->meta);
    mano_play_room_init(&playback->room);

    playback->claim = mano_take_activity_claim(playback->directory,
                                               strlen(playback->directory),
                                               (uint64_t)SDL_GetTicks());

    playback->sink = mano_replay_derive_sink_create();

    if (playback->sink == NULL ||
        mano_task_pool_create(2, &playback->workers) != MANO_OK) {
        mano_playback_destroy(playback);
        return NULL;
    }

    playback_submit_claim(playback, false);

    playback->voices = mano_playback_audio_create(
        playback->workers, mano_game_audio(game), playback->directory,
        strlen(playback->directory));

    playback->music =
        mano_play_music_director_create(mano_game_music_arbitrator(game));

    mano_playback_load_job_t *job = calloc(1U, sizeof(*job));

    if (job == NULL) {
        playback->state = MANO_PLAYBACK_FAILED;

        playback->error =
            mano_recording_text_localized("recordingErrorOpen",
                                          sizeof("recordingErrorOpen") - 1U)
                .text;

        return playback;
    }

    job->sink = playback->sink;
    job->directory = malloc(directory_size + 1U);

    if (job->directory != NULL) {
        memcpy(job->directory, directory, directory_size);
        job->directory[directory_size] = '\0';
    }

    if (job->directory == NULL ||
        !playback_submit(
            playback,
            (mano_playback_work_t){.run = playback_load_run, .context = job})) {
        free(job->directory);
        free(job);
        playback->state = MANO_PLAYBACK_FAILED;

        playback->error =
            mano_recording_text_localized("recordingErrorOpen",
                                          sizeof("recordingErrorOpen") - 1U)
                .text;
    }

    return playback;
}

void mano_playback_destroy(mano_playback_t *playback) {
    if (playback == NULL) {
        return;
    }

    mano_audio_t *audio = mano_game_audio(playback->game);

    if (audio != NULL && playback->music != NULL) {
        mano_play_music_director_stop(playback->music, audio);
    }

    playback_submit_claim(playback, true);
    mano_task_pool_destroy(playback->workers);
    mano_play_music_director_destroy(playback->music);
    mano_playback_audio_destroy(playback->voices);
    mano_replay_derive_sink_destroy(playback->sink);
    mano_activity_claim_destroy(&playback->claim);
    mano_play_room_destroy(&playback->room);
    mano_manifest_destroy(&playback->meta);
    free(playback->label);
    free(playback->error);
    free(playback->directory);
    free(playback);
}

mano_playback_status_t mano_playback_state(const mano_playback_t *playback) {
    return playback == NULL ? MANO_PLAYBACK_FAILED : playback->state;
}

const char *mano_playback_error(const mano_playback_t *playback) {
    return playback != NULL && playback->error != NULL ? playback->error : "";
}

const char *mano_playback_directory(const mano_playback_t *playback) {
    return playback != NULL && playback->directory != NULL ? playback->directory
                                                           : "";
}

bool mano_playback_busy(const mano_playback_t *playback) {
    if (playback == NULL) {
        return false;
    }

    return playback->state == MANO_PLAYBACK_LOADING ||
           playback->derive_running || playback->derive_pending ||
           mano_playback_audio_busy(playback->voices);
}

void mano_playback_set_reveal(mano_playback_t *playback, bool enabled) {
    if (playback == NULL || playback->reveal_enabled == enabled) {
        return;
    }

    playback->reveal_enabled = enabled;

    if (!enabled) {
        playback->reveal_start_ns = 0U;
        playback->reveal_done = true;
    }
}

float mano_playback_reveal(const mano_playback_t *playback) {
    if (playback == NULL || !playback->reveal_enabled ||
        playback->reveal_done) {
        return 0.0F;
    }

    const uint64_t now = SDL_GetTicksNS();

    if (playback->reveal_start_ns == 0U || now <= playback->reveal_start_ns) {
        return 1.0F;
    }

    const uint64_t elapsed = now - playback->reveal_start_ns;

    if (elapsed >= MANO_PLAYBACK_REVEAL_NS) {
        return 0.0F;
    }

    return 1.0F - (float)((double)elapsed / (double)MANO_PLAYBACK_REVEAL_NS);
}

mano_play_room_t *mano_playback_room(mano_playback_t *playback) {
    return playback == NULL ? NULL : &playback->room;
}

double mano_playback_position(const mano_playback_t *playback) {
    return playback == NULL ? 0.0 : playback->position;
}

double mano_playback_duration(const mano_playback_t *playback) {
    return playback == NULL ? 0.0 : (double)playback->duration_ms / 1000.0;
}

uint64_t *mano_playback_utterance_times_ms(const mano_playback_t *playback,
                                           size_t *out_count) {
    *out_count = 0U;

    if (playback == NULL || playback->source == NULL) {
        return NULL;
    }

    uint64_t *times = NULL;
    size_t count = 0U;

    for (size_t i = 0U; i < playback->source->event_count; ++i) {
        const mano_recording_event_t *event = &playback->source->events[i];

        if (event->kind == MANO_EVENT_KIND_CHAT && event->chat.text != NULL &&
            event->chat.text[0] != '\0') {
            uint64_t *next = realloc(times, (count + 1U) * sizeof(*times));

            if (next == NULL) {
                break;
            }

            times = next;
            times[count++] = event->time_ms;
        }
    }

    *out_count = count;
    return times;
}

bool mano_playback_paused(const mano_playback_t *playback) {
    return playback != NULL && playback->paused;
}

void mano_playback_set_paused(mano_playback_t *playback, bool value) {
    if (playback != NULL) {
        playback_set_paused(playback, value);
    }
}

void mano_playback_toggle_paused(mano_playback_t *playback) {
    if (playback != NULL) {
        playback_set_paused(playback, !playback->paused);
    }
}

void mano_playback_seek(mano_playback_t *playback, double seconds) {
    if (playback != NULL) {
        playback_seek_to(playback, seconds);
    }
}

bool mano_playback_has_camera_scene(const mano_playback_t *playback) {
    return playback != NULL && playback->has_camera_scene;
}

int mano_playback_camera_scene(const mano_playback_t *playback) {
    return playback == NULL ? MANO_REPLAY_CAMERA_NONE : playback->camera_scene;
}

void mano_playback_set_camera_scene(mano_playback_t *playback, bool has_scene,
                                    int scene) {
    if (playback != NULL) {
        playback_set_camera(playback, has_scene, scene);
    }
}

bool mano_playback_voice_active(const mano_playback_t *playback) {
    return playback != NULL &&
           mano_playback_audio_active(playback->voices,
                                      playback_position_ms(playback));
}

uint64_t mano_playback_dialog_time_ms(const mano_playback_t *playback) {
    return playback == NULL ? 0U : playback->cursor.dialog_time_ms;
}

const char *mano_playback_room_label(const mano_playback_t *playback) {
    return playback != NULL && playback->label != NULL ? playback->label : "";
}

void mano_playback_submit_move(mano_playback_t *playback, int scene) {
    playback_set_camera(playback, true, scene);
}

void mano_playback_submit_teleport(mano_playback_t *playback, uint32_t target) {
    if (playback == NULL) {
        return;
    }

    const mano_play_player_t *member =
        mano_play_room_player_by_id_const(&playback->room, target);

    if (member != NULL && member->info.scene >= 0) {
        playback_set_camera(playback, true, member->info.scene);
    }
}

bool mano_playback_history_voice_available(const mano_playback_t *playback,
                                           uint32_t utterance) {
    return playback != NULL &&
           mano_playback_audio_history_available(playback->voices, utterance);
}

void mano_playback_history_play_voice(mano_playback_t *playback,
                                      uint32_t utterance) {
    if (playback != NULL) {
        mano_playback_audio_play_history(playback->voices, utterance);
    }
}

void mano_playback_history_stop_voice(mano_playback_t *playback) {
    if (playback != NULL) {
        mano_playback_audio_stop_history(playback->voices);
    }
}

bool mano_playback_history_voice_playing(const mano_playback_t *playback) {
    return playback != NULL &&
           mano_playback_audio_history_playing(playback->voices);
}

char *mano_playback_item_image_path(const mano_playback_t *playback,
                                    const uint8_t hash[32]) {
    if (playback == NULL || playback->source == NULL) {
        return NULL;
    }

    for (size_t i = 0U; i < playback->source->available_item_image_count; ++i) {
        if (memcmp(playback->source->available_item_images[i], hash, 32U) !=
            0) {
            continue;
        }

        mano_sha256_digest_t digest = {0};
        memcpy(digest.bytes, hash, sizeof(digest.bytes));
        char *rel = mano_item_image_rel(digest).text;

        if (rel == NULL) {
            return NULL;
        }

        char *path = mano_definition_asset_path(playback->directory,
                                                strlen(playback->directory),
                                                rel, strlen(rel))
                         .text;

        free(rel);
        return path;
    }

    return NULL;
}
