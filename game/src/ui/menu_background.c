#include "manotete/game/ui/menu_background.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/ui/context.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/game.h"
#include "manotete/game/play/room.h"
#include "manotete/game/play/rules.h"
#include "manotete/game/play/stage_motion.h"
#include "manotete/game/recording/playback.h"
#include "manotete/game/ui/menu_background_stage.h"
#include "manotete/game/ui/menu_scene_choice.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/stage_sprite_layout.h"

#define MANO_MENU_START_MARGIN_SECONDS 30.0
#define MANO_MENU_UTTERANCE_LEAD_SECONDS 3.0
#define MANO_MENU_CAMERA_INTERVAL_SECONDS 5.0
#define MANO_MENU_SCENE_FADE_SECONDS 0.35F
#define MANO_MENU_VOICE_PAUSE_SECONDS 5.0
#define MANO_MENU_TEXT_PAUSE_MS 7000.0

typedef enum mano_menu_scene_fade_phase {
    MANO_MENU_SCENE_FADE_NONE = 0,
    MANO_MENU_SCENE_FADE_OUT,
    MANO_MENU_SCENE_FADE_BLACK,
    MANO_MENU_SCENE_FADE_IN
} mano_menu_scene_fade_phase_t;

struct mano_menu_background {
    mano_game_t *game;
    char *directory;
    mano_playback_t *playback;
    uint32_t seed;
    bool started;
    bool ready;
    bool failed;
    bool scene_picked;
    double camera_elapsed;
    double camera_interval;
    uint64_t switch_ms;
    bool voice_wait;
    double no_voice_elapsed;
    mano_menu_scene_fade_phase_t scene_fade;
    float scene_fade_alpha;
    bool has_pending_scene;
    int pending_scene;
    mano_menu_subtitle_t subtitle;
};

static double random_between(uint32_t *seed, double low, double high) {
    *seed ^= *seed << 13U;
    *seed ^= *seed >> 17U;
    *seed ^= *seed << 5U;
    return low + ((double)(*seed % 1000000U) / 1000000.0) * (high - low);
}

static uint64_t position_ms(const mano_menu_background_t *bg) {
    return (uint64_t)(mano_playback_position(bg->playback) * 1000.0);
}

static bool watched_scene(const mano_menu_background_t *bg, int *out_scene) {
    const mano_play_room_t *room = mano_playback_room(bg->playback);
    int32_t scene = 0;

    if (room != NULL && mano_play_room_current_scene(room, &scene)) {
        *out_scene = (int)scene;
        return true;
    }

    if (mano_playback_has_camera_scene(bg->playback)) {
        *out_scene = mano_playback_camera_scene(bg->playback);
        return true;
    }

    return false;
}

static const char *watched_scene_image(const mano_play_room_t *room,
                                       bool has_scene, int scene) {
    if (room == NULL || !has_scene || scene < 0 ||
        (size_t)scene >= room->map.scenes.count) {
        return NULL;
    }

    return room->map.scenes.items[scene].image;
}

static void prefetch_watched_resources(const mano_menu_background_t *bg) {
    mano_asset_cache_t *assets = mano_game_assets(bg->game);
    const mano_play_room_t *room = mano_playback_room(bg->playback);

    if (assets == NULL || room == NULL) {
        return;
    }

    int scene = 0;
    const char *image =
        watched_scene_image(room, watched_scene(bg, &scene), scene);

    if (image != NULL && image[0] != '\0') {
        mano_asset_cache_prefetch(assets, image, strlen(image));
    }

    for (size_t index = 0U; index < room->players.count; ++index) {
        const mano_play_player_t *member = &room->players.items[index];

        if (member->info.in_game == 0 ||
            member->alpha <= MANO_PLAY_STAGE_MINIMUM_OPACITY) {
            continue;
        }

        const uint32_t expression = mano_play_rules_current_expression(member);

        const char *path = mano_play_rules_expression_path(member, expression);

        if (path != NULL && path[0] != '\0') {
            mano_asset_cache_prefetch(assets, path, strlen(path));
        }
    }
}

static bool watched_resources_ready(const mano_menu_background_t *bg) {
    const mano_asset_cache_t *assets = mano_game_assets(bg->game);
    const mano_play_room_t *room = mano_playback_room(bg->playback);

    if (assets == NULL || room == NULL) {
        return true;
    }

    int scene = 0;
    const char *image =
        watched_scene_image(room, watched_scene(bg, &scene), scene);

    if (image != NULL && image[0] != '\0' &&
        !mano_asset_cache_settled(assets, image, strlen(image))) {
        return false;
    }

    for (size_t index = 0U; index < room->players.count; ++index) {
        const mano_play_player_t *member = &room->players.items[index];

        if (member->info.in_game == 0 ||
            member->alpha <= MANO_PLAY_STAGE_MINIMUM_OPACITY) {
            continue;
        }

        const uint32_t expression = mano_play_rules_current_expression(member);

        const char *path = mano_play_rules_expression_path(member, expression);

        if (path != NULL && path[0] != '\0' &&
            !mano_asset_cache_settled(assets, path, strlen(path))) {
            return false;
        }
    }

    return true;
}

static bool choose_camera_scene(mano_menu_background_t *bg, bool has_current,
                                int current, int *out_scene) {
    mano_camera_scene_choice_t choice = {
        .has_current = has_current,
        .current = current,
        .has_speaking =
            mano_menu_subtitle_scene(&bg->subtitle, &choice.speaking),
    };

    return mano_menu_scene_choose(mano_playback_room(bg->playback), choice,
                                  &bg->seed, out_scene);
}

static void menu_start(mano_menu_background_t *bg) {
    bg->started = true;

    const double duration = mano_playback_duration(bg->playback);

    if (duration <= MANO_MENU_START_MARGIN_SECONDS) {
        bg->failed = true;
        return;
    }

    const double latest = fmax(0.0, duration - MANO_MENU_START_MARGIN_SECONDS);
    double seek_seconds = random_between(&bg->seed, 0.0, latest);

    mano_playback_set_paused(bg->playback, false);
    mano_playback_seek(bg->playback, seek_seconds);
    bg->switch_ms = (uint64_t)(seek_seconds * 1000.0);
    bg->camera_elapsed = 0.0;
    bg->camera_interval = MANO_MENU_CAMERA_INTERVAL_SECONDS;
    bg->voice_wait = false;
    bg->no_voice_elapsed = 0.0;
    mano_menu_subtitle_reset(&bg->subtitle, bg->switch_ms);
}

static void await_first_scene(mano_menu_background_t *bg) {
    if (mano_playback_busy(bg->playback)) {
        return;
    }

    if (!bg->scene_picked) {
        bg->scene_picked = true;
        int scene = 0;

        if (choose_camera_scene(bg, false, 0, &scene)) {
            mano_playback_set_camera_scene(bg->playback, true, scene);
        }
    }

    prefetch_watched_resources(bg);

    if (!mano_playback_busy(bg->playback) && watched_resources_ready(bg)) {
        bg->ready = true;
    }
}

static bool text_pause_pending(const mano_menu_background_t *bg) {
    const mano_play_room_t *room = mano_playback_room(bg->playback);

    if (room == NULL || !room->dialog_active || room->dialog_voice) {
        return false;
    }

    const uint64_t dialog_ms = mano_playback_dialog_time_ms(bg->playback);

    if (dialog_ms < bg->switch_ms) {
        return false;
    }

    const double elapsed_ms =
        (mano_playback_position(bg->playback) * 1000.0) - (double)dialog_ms;

    return elapsed_ms < MANO_MENU_TEXT_PAUSE_MS;
}

static void switch_camera(mano_menu_background_t *bg) {
    if (bg->scene_fade != MANO_MENU_SCENE_FADE_NONE) {
        return;
    }

    const bool has_current = mano_playback_has_camera_scene(bg->playback);

    const int current =
        has_current ? mano_playback_camera_scene(bg->playback) : 0;

    int next = 0;

    bg->camera_elapsed = 0.0;
    bg->camera_interval = MANO_MENU_CAMERA_INTERVAL_SECONDS;
    bg->voice_wait = false;
    bg->no_voice_elapsed = 0.0;

    if (!choose_camera_scene(bg, has_current, current, &next) ||
        (has_current && next == current)) {
        return;
    }

    bg->has_pending_scene = true;
    bg->pending_scene = next;
    bg->scene_fade = MANO_MENU_SCENE_FADE_OUT;
    bg->scene_fade_alpha = 0.0F;
}

static void advance_scene_fade(mano_menu_background_t *bg, double dt) {
    const float step = (float)dt / MANO_MENU_SCENE_FADE_SECONDS;

    switch (bg->scene_fade) {
    case MANO_MENU_SCENE_FADE_NONE:
        break;

    case MANO_MENU_SCENE_FADE_OUT:
        bg->scene_fade_alpha = fminf(1.0F, bg->scene_fade_alpha + step);

        if (bg->scene_fade_alpha >= 1.0F) {
            bg->scene_fade_alpha = 1.0F;
            bg->scene_fade = MANO_MENU_SCENE_FADE_BLACK;
            bg->switch_ms = position_ms(bg);

            if (bg->has_pending_scene) {
                mano_playback_set_camera_scene(bg->playback, true,
                                               bg->pending_scene);

                bg->has_pending_scene = false;
            }
        }

        break;

    case MANO_MENU_SCENE_FADE_BLACK:
        prefetch_watched_resources(bg);

        if (!mano_playback_busy(bg->playback) && watched_resources_ready(bg)) {
            bg->scene_fade = MANO_MENU_SCENE_FADE_IN;
        }

        break;

    case MANO_MENU_SCENE_FADE_IN:
        bg->scene_fade_alpha = fmaxf(0.0F, bg->scene_fade_alpha - step);

        if (bg->scene_fade_alpha <= 0.0F) {
            bg->scene_fade_alpha = 0.0F;
            bg->scene_fade = MANO_MENU_SCENE_FADE_NONE;
        }

        break;
    }
}

static void advance_camera(mano_menu_background_t *bg, double dt) {
    if (bg->scene_fade != MANO_MENU_SCENE_FADE_NONE) {
        return;
    }

    bg->camera_elapsed += dt;

    const bool voice = mano_playback_voice_active(bg->playback);

    if (bg->voice_wait) {
        bg->no_voice_elapsed = voice ? 0.0 : bg->no_voice_elapsed + dt;
    }

    if (bg->camera_elapsed < bg->camera_interval) {
        return;
    }

    if (voice) {
        bg->voice_wait = true;
        bg->no_voice_elapsed = 0.0;
        return;
    }

    if (bg->voice_wait) {
        if (bg->no_voice_elapsed < MANO_MENU_VOICE_PAUSE_SECONDS) {
            return;
        }

        bg->voice_wait = false;
    }

    if (text_pause_pending(bg)) {
        return;
    }

    switch_camera(bg);
}

mano_menu_background_t *mano_menu_background_create(mano_game_t *game,
                                                    const char *directory,
                                                    size_t directory_size) {
    if (directory == NULL || directory_size == 0U) {
        return NULL;
    }

    mano_menu_background_t *bg = calloc(1U, sizeof(*bg));

    if (bg == NULL) {
        return NULL;
    }

    bg->directory = malloc(directory_size + 1U);

    if (bg->directory == NULL) {
        free(bg);
        return NULL;
    }

    memcpy(bg->directory, directory, directory_size);
    bg->directory[directory_size] = '\0';
    bg->game = game;
    bg->seed = 0x9E3779B9U;
    bg->camera_interval = MANO_MENU_CAMERA_INTERVAL_SECONDS;
    bg->playback = mano_playback_create(game, bg->directory, directory_size);

    if (bg->playback == NULL) {
        free(bg->directory);
        free(bg);
        return NULL;
    }

    return bg;
}

void mano_menu_background_destroy(mano_menu_background_t *bg) {
    if (bg == NULL) {
        return;
    }

    mano_playback_destroy(bg->playback);
    mano_menu_subtitle_destroy(&bg->subtitle);
    free(bg->directory);
    free(bg);
}

void mano_menu_background_update(mano_menu_background_t *bg) {
    mano_playback_update(bg->playback);

    if (mano_playback_state(bg->playback) == MANO_PLAYBACK_LOADING) {
        return;
    }

    if (mano_playback_state(bg->playback) == MANO_PLAYBACK_FAILED) {
        bg->failed = true;
        bg->ready = false;
        return;
    }

    if (!bg->started) {
        menu_start(bg);
    }

    if (bg->failed) {
        return;
    }

    if (!bg->ready) {
        await_first_scene(bg);
        return;
    }

    const double dt = (double)mano_frame_metrics_dt(
        mano_frame_metrics_of(mano_context_frame(mano_game_ui(bg->game))));

    advance_scene_fade(bg, dt);
    advance_camera(bg, dt);

    const mano_play_room_t *room = mano_playback_room(bg->playback);

    const char *speaker = room != NULL && room->dialog_speaker_name != NULL
                              ? room->dialog_speaker_name
                              : "";

    const char *text =
        room != NULL && room->dialog_text != NULL ? room->dialog_text : "";

    int scene = 0;

    if (room != NULL && room->shown.active && room->has_listener_scene) {
        scene = room->listener_scene;
    }

    bg->subtitle.has_scene = true;
    bg->subtitle.scene = scene;

    mano_menu_subtitle_advance(
        &bg->subtitle, speaker, strlen(speaker), text, strlen(text),
        room != NULL && room->dialog_active, room != NULL && room->dialog_voice,
        mano_playback_dialog_time_ms(bg->playback),
        mano_playback_voice_active(bg->playback),
        mano_playback_position(bg->playback), dt);
}

static void draw_watched_background(const mano_menu_background_t *bg,
                                    mano_draw_list_t *draw,
                                    mano_rect_t viewport) {
    const mano_play_room_t *room = mano_playback_room(bg->playback);
    int scene = 0;
    const char *path =
        watched_scene_image(room, watched_scene(bg, &scene), scene);

    if (path == NULL || path[0] == '\0') {
        mano_draw_list_fill(draw, viewport, mano_play_stage_fill);
        return;
    }

    mano_play_stage_image_t image = {0};

    if (!mano_play_resolve_stage_image(bg->game, path, strlen(path), &image)) {
        mano_draw_list_fill(draw, viewport, mano_play_stage_fill);
        return;
    }

    mano_stage_draw_background(draw, viewport, &image);
}

static void draw_watched_sprites(const mano_menu_background_t *bg,
                                 mano_draw_list_t *draw, mano_rect_t viewport) {
    const mano_play_room_t *room = mano_playback_room(bg->playback);

    if (room == NULL) {
        return;
    }

    for (size_t index = 0U; index < room->players.count; ++index) {
        const mano_play_player_t *member = &room->players.items[index];

        if (member->info.in_game == 0 ||
            member->alpha <= MANO_PLAY_STAGE_MINIMUM_OPACITY) {
            continue;
        }

        const uint32_t current = mano_play_rules_current_expression(member);

        const bool has_previous =
            member->has_previous_expression && member->expression_fade < 1.0F;

        const uint32_t earlier =
            has_previous ? member->previous_expression : current;

        const char *current_path =
            mano_play_rules_expression_path(member, current);

        mano_play_stage_image_t current_image = {0};
        const bool current_ready =
            current_path != NULL && current_path[0] != '\0' &&
            mano_play_resolve_stage_image(bg->game, current_path,
                                          strlen(current_path), &current_image);

        mano_play_stage_image_t earlier_image = {0};

        if (has_previous) {
            const char *earlier_path =
                mano_play_rules_expression_path(member, earlier);

            if (earlier_path != NULL && earlier_path[0] != '\0') {
                (void)mano_play_resolve_stage_image(bg->game, earlier_path,
                                                    strlen(earlier_path),
                                                    &earlier_image);
            }
        }

        if (!current_ready && !has_previous) {
            continue;
        }

        const mano_sprite_change_t change = {
            .previous = has_previous ? &earlier_image : NULL,
            .current = &current_image,
            .paint =
                {
                    .center_x = member->x,
                    .opacity = member->alpha,
                },
            .previous_humanoid =
                mano_play_rules_expression_humanoid(member, earlier),
            .current_humanoid =
                mano_play_rules_expression_humanoid(member, current),
            .fade = member->expression_fade,
        };

        const mano_stage_sprite_pair_t pair =
            mano_stage_make_sprite_pair(&change);

        mano_stage_sprite_change(draw, viewport, &pair);
    }
}

void mano_menu_background_draw(const mano_menu_background_t *bg,
                               const mano_frame_t *frame) {
    mano_draw_list_t *draw =
        mano_surface_painter_draw(mano_frame_surfaces(frame));

    const mano_rect_t viewport =
        mano_frame_metrics_viewport(mano_frame_metrics_of(frame));

    mano_draw_list_fill(draw, viewport, mano_theme_backdrop);
    draw_watched_background(bg, draw, viewport);
    draw_watched_sprites(bg, draw, viewport);

    mano_menu_background_draw_stage_mask(frame, bg->scene_fade_alpha);
}

bool mano_menu_background_ready(const mano_menu_background_t *bg) {
    return bg->ready;
}

bool mano_menu_background_failed(const mano_menu_background_t *bg) {
    return bg->failed;
}

bool mano_menu_background_ended(const mano_menu_background_t *bg) {
    if (mano_playback_state(bg->playback) == MANO_PLAYBACK_LOADING) {
        return false;
    }

    return mano_playback_position(bg->playback) >=
           mano_playback_duration(bg->playback);
}

const char *mano_menu_background_directory(const mano_menu_background_t *bg) {
    return bg->directory;
}

const mano_menu_subtitle_t *
mano_menu_background_subtitle(const mano_menu_background_t *bg) {
    return &bg->subtitle;
}
