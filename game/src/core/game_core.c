#include "manotete/game/core/game_core.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/engine/core/task_pool.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/inference/bridge.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/paths.h"
#include "manotete/engine/ui/context.h"
#include "manotete/engine/ui/focus_state.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/frame_metrics.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/dialog_host.h"
#include "manotete/game/core/lobby_form.h"
#include "manotete/game/core/menu_backdrop.h"
#include "manotete/game/core/package_flow.h"
#include "manotete/game/core/recording_flow.h"
#include "manotete/game/core/screen_router.h"
#include "manotete/game/core/settings.h"
#include "manotete/game/data/model_types.h"
#include "manotete/game/data/store.h"
#include "manotete/game/recording/paths.h"
#include "manotete/game/ui/script_editor_host.h"

#define MANO_SETTINGS_FILE_NAME "settings.json"

typedef struct {
    const mano_game_hooks_t *hooks;
    const char *root;
} mano_recover_context_t;

static void run_recover_recordings(void *context) {
    const mano_recover_context_t *recover = context;

    if (recover->hooks != NULL && recover->hooks->recover_recordings != NULL &&
        recover->root != NULL) {
        recover->hooks->recover_recordings(recover->hooks->user, recover->root,
                                           strlen(recover->root));
    }
}

static void copy_bounded(char *out, size_t capacity, const char *text,
                         size_t size) {
    if (capacity == 0U) {
        return;
    }

    if (text == NULL) {
        size = 0U;
    } else if (size == 0U) {
        size = strlen(text);
    }

    if (size >= capacity) {
        size = capacity - 1U;
    }

    memcpy(out, text, size);
    out[size] = '\0';
}

static bool is_input_event(uint32_t type) {
    switch (type) {
    case SDL_EVENT_MOUSE_MOTION:
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
    case SDL_EVENT_MOUSE_WHEEL:
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_TEXT_INPUT:
    case SDL_EVENT_TEXT_EDITING:
    case SDL_EVENT_FINGER_DOWN:
    case SDL_EVENT_FINGER_MOTION:
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_CANCELED:
        return true;
    default:
        return false;
    }
}

void mano_game_core_shutdown(mano_game_t *game) {
    const mano_game_hooks_t *hooks;

    if (game == NULL) {
        return;
    }

    hooks = mano_game_hooks(game);

    // Voice workers reach into the script work host and the inference bridge
    // it holds, so the external subsystem cancels them before the pools below
    // are joined.
    mano_menu_backdrop_shutdown(mano_game_backdrop(game));
    mano_recording_flow_shutdown(mano_game_recordings(game));

    if (hooks != NULL && hooks->library_destroy != NULL &&
        mano_recording_flow_library(mano_game_recordings(game)) != NULL) {
        hooks->library_destroy(hooks->user, mano_recording_flow_library(
                                                mano_game_recordings(game)));

        mano_recording_flow_set_library(mano_game_recordings(game), NULL);
    }

    // The pools join their workers before the job objects die.
    mano_task_pool_destroy(mano_game_tasks(game));
    mano_game_set_tasks(game, NULL);
    mano_task_pool_destroy(mano_game_online_tasks(game));
    mano_game_set_online_tasks(game, NULL);
    mano_package_flow_shutdown(mano_game_packages(game));
    mano_asset_cache_destroy(mano_game_assets(game));
    mano_game_set_assets(game, NULL);

    if (mano_game_gpu(game) != NULL &&
        *mano_game_github_icon(game) != MANO_TEXTURE_NONE) {
        mano_renderer_texture_destroy(mano_game_gpu(game),
                                      *mano_game_github_icon(game));

        *mano_game_github_icon(game) = MANO_TEXTURE_NONE;
    }

    free(mano_game_take_recover_root(game));
}

bool mano_game_core_configure_runtime(mano_game_t *game,
                                      const mano_game_config_t *source) {
    uint64_t now;

    if (game == NULL || source == NULL || source->ui == NULL) {
        return false;
    }

    mano_game_set_app(game, source->app);
    mano_game_set_gpu(game, source->gpu);
    mano_game_set_ui(game, source->ui);
    mano_game_set_audio(game, source->audio);

    if (source->version != NULL && source->version[0] != '\0') {
        mano_game_set_version(game, source->version);
    } else {
#ifdef MANO_PROJECT_VERSION
        mano_game_set_version(game, MANO_PROJECT_VERSION);
#else
        mano_game_set_version(game, "");
#endif
    }

    mano_game_set_screen(game, MANO_SCREEN_MENU);
    now = SDL_GetTicksNS();
    *mano_game_fps_window_start_ns(game) = now;
    *mano_game_last_frame_ns(game) = now;
    return true;
}

bool mano_game_core_setup_saved_state(mano_game_t *game) {
    const mano_settings_t *settings;
    const char *nickname;
    const char *language;
    const mano_character_list_t *characters;
    size_t index;
    bool renamed;
    size_t language_size;

    renamed = mano_game_load_settings_and_store(game);
    settings = mano_game_settings_const(game);
    nickname = mano_settings_text(settings->nickname);

    copy_bounded(mano_game_nickname_buffer(game), MANO_NAME_CAPACITY, nickname,
                 0U);

    *mano_game_translation_available(game) =
        mano_bridge_translation_available();

    language = mano_settings_text(settings->language);
    language_size = strlen(language);

    if (language_size != 0U) {
        const char *active;

        mano_locale_set_language(mano_locale_instance(), language,
                                 language_size);

        active = mano_locale_language(mano_locale_instance());

        (void)mano_settings_set_text(&mano_game_settings(game)->language,
                                     active,
                                     active == NULL ? 0U : strlen(active));
    }

    if (!*mano_game_translation_available(game) &&
        !mano_game_settings_const(game)->online_mt) {
        mano_game_settings(game)->online_mt = true;

        mano_settings_save(mano_game_settings_const(game),
                           mano_game_settings_path(game));
    }

    mano_game_apply_title(game);

    const char *default_room_name =
        mano_locale_tr(mano_locale_instance(), "defaultRoomName",
                       sizeof("defaultRoomName") - 1U);

    mano_lobby_form_fill_from_settings(
        mano_game_lobby(game), mano_game_settings_const(game),
        default_room_name,
        default_room_name == NULL ? 0U : strlen(default_room_name));

    characters = mano_store_characters(mano_game_data(game));

    if (characters != NULL) {
        const char *wanted = mano_settings_text(
            mano_game_settings_const(game)->lobby_character_id);

        for (index = 0U; index < characters->count; ++index) {
            if (characters->items[index].id != NULL && wanted[0] != '\0' &&
                strcmp(characters->items[index].id, wanted) == 0) {
                mano_lobby_form_state(mano_game_lobby(game))->character_index =
                    index;

                break;
            }
        }
    }

    (void)mano_lobby_form_assign_lobby_roles(
        &mano_game_settings_const(game)->lobby_roles,
        characters == NULL ? NULL : characters->items,
        characters == NULL ? 0U : characters->count,
        &mano_lobby_form_state(mano_game_lobby(game))->prepared_roles);

    if (renamed) {
        mano_game_save_settings(game);
    }

    return true;
}

bool mano_game_core_start_services(mano_game_t *game,
                                   const mano_game_config_t *source) {
    const mano_game_hooks_t *hooks = mano_game_hooks(game);
    const char *user_dir;
    mano_text_result_t root;
    size_t root_size;
    void *library;
    mano_task_pool_t *tasks = NULL;
    mano_task_pool_t *online_tasks = NULL;

    if (source == NULL || source->gpu == NULL || source->audio == NULL ||
        mano_game_data(game) == NULL) {
        return false;
    }

    user_dir = mano_store_user_dir(mano_game_data(game));

    mano_game_set_assets(game, mano_asset_cache_create(
                                   source->gpu, user_dir,
                                   user_dir != NULL ? strlen(user_dir) : 0U));

    if (mano_task_pool_create(1, &tasks) != MANO_OK) {
        return false;
    }

    if (mano_task_pool_create(1, &online_tasks) != MANO_OK) {
        mano_task_pool_destroy(tasks);
        return false;
    }

    mano_game_set_tasks(game, tasks);
    mano_game_set_online_tasks(game, online_tasks);
    mano_package_flow_set_tasks(mano_game_packages(game), tasks);
    mano_recording_flow_set_tasks(mano_game_recordings(game), tasks);

    root = mano_recordings_root(user_dir, strlen(user_dir));

    if (root.status != MANO_OK) {
        return false;
    }

    root_size = strlen(root.text);
    mano_game_set_recover_root(game, root.text);

    mano_recording_flow_set_root(mano_game_recordings(game), root.text,
                                 root_size);

    library = hooks != NULL && hooks->library_create != NULL
                  ? hooks->library_create(hooks->user, root.text, root_size)
                  : NULL;

    mano_recording_flow_set_library(mano_game_recordings(game), library);

    if (hooks != NULL && hooks->recover_recordings != NULL) {
        mano_recover_context_t *recover = malloc(sizeof(*recover));

        if (recover != NULL) {
            recover->hooks = hooks;
            recover->root = root.text;

            (void)mano_task_pool_submit(
                tasks,
                (mano_task_pool_job_t){.run = run_recover_recordings,
                                       .context = recover},
                (mano_task_pool_job_t){NULL, NULL});
        }
    }

    if (mano_game_assets(game) != NULL) {
        mano_audio_set_music_volume(
            source->audio, mano_game_settings_const(game)->music_volume);

        mano_audio_set_voice_volume(
            source->audio, mano_game_settings_const(game)->voice_volume);
    }

    mano_game_refresh_menu_background(game);
    return true;
}

void mano_game_core_apply_window_mode(mano_game_t *game) {
    bool fullscreen = mano_game_settings_const(game)->display_mode == 0;

    *mano_game_fullscreen(game) = fullscreen;

    if (mano_game_app(game) != NULL) {
        SDL_SetWindowFullscreen(mano_app_window(mano_game_app(game)),
                                fullscreen ? SDL_WINDOW_FULLSCREEN : 0U);
    }
}

void mano_game_core_handle_event(mano_game_t *game, const SDL_Event *event) {
    if (game == NULL || event == NULL) {
        return;
    }

    if (mano_game_ui(game) != NULL) {
        mano_context_handle_event(mano_game_ui(game), event);
    }

    if (mano_game_script_view(game) != NULL && is_input_event(event->type)) {
        // An export capture renders through this same UI context inside the
        // update, consuming events before the app frame can react to them.
        mano_script_state_set_input_seen(mano_game_script_view(game), true);
    }
}

void mano_game_core_update(mano_game_t *game, const mano_app_frame_t *window) {
    const mano_game_hooks_t *hooks = mano_game_hooks(game);
    uint64_t frame_ns;
    float delta;
    mano_frame_t *frame;
    float alpha;
    float cover;

    if (game == NULL || window == NULL || mano_game_ui(game) == NULL) {
        return;
    }

    mano_dialog_host_process_dialog_result(mano_game_dialogs(game));
    mano_game_poll_import(game);
    mano_package_flow_poll_import(mano_game_packages(game));
    mano_package_flow_poll_export(mano_game_packages(game));
    mano_package_flow_poll_script_package(mano_game_packages(game));

    if (mano_game_assets(game) != NULL) {
        mano_asset_cache_pump(mano_game_assets(game));
    }

    mano_dialog_host_pump_file_failures(mano_game_dialogs(game));

    if (mano_game_script_view(game) != NULL &&
        mano_script_state_input_seen(mano_game_script_view(game))) {
        mano_script_state_set_input_seen(mano_game_script_view(game), false);
    } else if (hooks != NULL && hooks->script_export_update != NULL) {
        hooks->script_export_update(hooks->user);
    }

    frame_ns = SDL_GetTicksNS();
    delta = (float)(double)(frame_ns - *mano_game_last_frame_ns(game)) / 1.0e9F;
    *mano_game_last_frame_ns(game) = frame_ns;

    mano_context_begin_frame(
        mano_game_ui(game),
        (mano_dp_extent_t){.width = window->width, .height = window->height},
        (mano_pixel_extent_t){.width = window->pixel_width,
                              .height = window->pixel_height},
        delta);

    mano_game_update_recording_flow(game);

    mano_screen_router_update_transition(
        mano_game_screens(game),
        mano_frame_metrics_dt(mano_frame_metrics_of_const(
            mano_context_frame(mano_game_ui(game)))));

    mano_screen_router_release_pending_assets(mano_game_screens(game));

    frame = mano_context_frame(mano_game_ui(game));
    alpha = mano_screen_router_transition_alpha(mano_game_screens(game));
    cover = mano_screen_router_menu_cover(mano_game_screens(game));

    mano_focus_state_set_blocked(
        mano_frame_focus(frame),
        mano_screen_router_transition_pending(mano_game_screens(game)) ||
            alpha > 0.0F || cover > 0.0F ||
            (hooks != NULL && hooks->overlay_blocking != NULL &&
             hooks->overlay_blocking(hooks->user)));

    if (*mano_game_language_changed(game)) {
        *mano_game_language_changed(game) = false;
        mano_context_reset_text_cache(mano_game_ui(game));
    }

    mano_game_dispatch_screen(game);

    if (hooks != NULL && hooks->draw_overlays != NULL) {
        hooks->draw_overlays(hooks->user);
    }

    alpha = mano_screen_router_transition_alpha(mano_game_screens(game));
    cover = mano_screen_router_menu_cover(mano_game_screens(game));
    mano_context_set_cover(mano_game_ui(game), alpha > cover ? alpha : cover);
    mano_context_end_frame(mano_game_ui(game));
}

void mano_game_core_draw(mano_game_t *game, const mano_app_frame_t *frame) {
    uint64_t now;
    uint64_t elapsed;
    float measured;
    SDL_DisplayID display;
    const SDL_DisplayMode *mode;

    if (game == NULL || frame == NULL || mano_game_gpu(game) == NULL ||
        mano_game_ui(game) == NULL) {
        return;
    }

    mano_renderer_begin_frame(
        mano_game_gpu(game),
        (mano_pixel_size_t){.width = frame->pixel_width,
                            .height = frame->pixel_height});

    mano_context_render(mano_game_ui(game));
    mano_renderer_present(mano_game_gpu(game));

    now = SDL_GetTicksNS();
    ++(*mano_game_fps_frame_count(game));
    elapsed = now - *mano_game_fps_window_start_ns(game);

    if (elapsed >= 1000000000ULL) {
        measured =
            (float)*mano_game_fps_frame_count(game) * 1.0e9F / (float)elapsed;

        // A vsynced swap chain can queue presents faster than it shows them.
        if (mano_game_app(game) != NULL) {
            display =
                SDL_GetDisplayForWindow(mano_app_window(mano_game_app(game)));

            mode = SDL_GetCurrentDisplayMode(display);

            if (mode != NULL && mode->refresh_rate > 1.0F &&
                measured > mode->refresh_rate) {
                measured = mode->refresh_rate;
            }
        }

        *mano_game_fps(game) = measured;
        *mano_game_fps_frame_count(game) = 0U;
        *mano_game_fps_window_start_ns(game) = now;
    }
}
