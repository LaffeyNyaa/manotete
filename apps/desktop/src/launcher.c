#include "manotete/apps/launcher.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/media/audio.h"
#include "manotete/engine/platform/app.h"
#include "manotete/engine/platform/cache.h"
#include "manotete/engine/ui/context.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/headless.h"
#include "manotete/game/core/headless_ops.h"
#include "manotete/game/play/voice_rules.h"

#include "manotete/apps/console_host.h"
#include "manotete/apps/exit_code.h"
#include "manotete/apps/game_wiring.h"

// One frame may spend only this long packing baked glyphs so the progress bar
// keeps animating.
#define MANO_LAUNCHER_FONT_BAKE_BUDGET_US 1500U

// The shader warm-up is a short fixed stage, so it owns only a small first
// slice of the one axis both stages share and the bar never restarts.
#define MANO_LAUNCHER_SHADER_PROGRESS_SHARE 0.15F

// The migration already finished before the window existed, so it only claims
// a small leading slice of the shared bar that shows as completed at once.
#define MANO_LAUNCHER_MIGRATE_PROGRESS_SHARE 0.1F

// How long the finished migration keeps the bar's title on its own label
// before the shader and font stages take the axis over.
#define MANO_LAUNCHER_MIGRATE_HOLD_MS 600U

#define MANO_LAUNCHER_HEADLESS_TICK_MS 10U

struct mano_launcher {
    mano_console_host_t *console;
    bool migrated;
};

typedef struct mano_launcher_session {
    mano_game_t *game;
    mano_game_wiring_t *wiring;
} mano_launcher_session_t;

static void mano_launcher_on_event(void *user, const SDL_Event *event) {
    mano_launcher_session_t *session = user;
    mano_game_handle_event(session->game, event);
}

static void mano_launcher_on_update(void *user, const mano_app_frame_t *frame) {
    mano_launcher_session_t *session = user;
    mano_game_wiring_update_session(session->wiring);
    mano_game_update(session->game, frame);
}

static void mano_launcher_on_draw(void *user, const mano_app_frame_t *frame) {
    mano_launcher_session_t *session = user;
    mano_game_draw(session->game, frame);
}

static float mano_launcher_loading_progress(const mano_renderer_t *gpu,
                                            bool shader_phase,
                                            float font_fraction) {
    if (!shader_phase) {
        return font_fraction;
    }

    float shader_fraction = 1.0F;

    if (mano_renderer_shader_cache_pending(gpu)) {
        const mano_shader_cache_status_t counts =
            mano_renderer_shader_cache_progress(gpu);

        if (counts.total > 0U) {
            shader_fraction = (float)counts.step / (float)counts.total;
        }
    }

    return (MANO_LAUNCHER_SHADER_PROGRESS_SHARE * shader_fraction) +
           ((1.0F - MANO_LAUNCHER_SHADER_PROGRESS_SHARE) * font_fraction);
}

static mano_splash_phase_t mano_launcher_splash_stage(bool migrating,
                                                      bool shaders_pending) {
    if (migrating) {
        return MANO_SPLASH_PHASE_MIGRATE;
    }

    return shaders_pending ? MANO_SPLASH_PHASE_SHADERS
                           : MANO_SPLASH_PHASE_FONTS;
}

static float mano_launcher_combined_progress(bool migrated, bool migrating,
                                             bool rest_pending, float base) {
    if (migrating) {
        return rest_pending ? MANO_LAUNCHER_MIGRATE_PROGRESS_SHARE : 1.0F;
    }

    if (!migrated) {
        return base;
    }

    return MANO_LAUNCHER_MIGRATE_PROGRESS_SHARE +
           ((1.0F - MANO_LAUNCHER_MIGRATE_PROGRESS_SHARE) * base);
}

static int mano_launcher_run_import(const char *package) {
    if (package == NULL) {
        return MANO_EXIT_CODE_FAILED;
    }

    return mano_headless_import(package, strlen(package))
               ? MANO_EXIT_CODE_COMPLETED
               : MANO_EXIT_CODE_FAILED;
}

static int mano_launcher_run_map(const mano_launcher_t *launcher,
                                 const char *map_query) {
    if (map_query == NULL) {
        return MANO_EXIT_CODE_FAILED;
    }

    mano_headless_server_t *server = mano_headless_server_create();

    if (server == NULL) {
        mano_log_message_args(MANO_LOG_LEVEL_ERROR, "logUnexpectedError",
                              "headless server");

        return MANO_EXIT_CODE_FAILED;
    }

    if (!mano_headless_server_open(server, map_query, strlen(map_query))) {
        mano_headless_server_destroy(server);
        return MANO_EXIT_CODE_FAILED;
    }

    for (;;) {
        // A control event from before SDL's event queue existed never reached
        // it, so it is honoured here as well.
        if (mano_console_host_interrupted(launcher->console)) {
            mano_headless_server_destroy(server);
            return MANO_EXIT_CODE_INTERRUPTED;
        }

        if (!mano_headless_server_tick(server)) {
            break;
        }

        SDL_Delay(MANO_LAUNCHER_HEADLESS_TICK_MS);
    }

    const bool failed = mano_headless_server_failed(server);
    mano_headless_server_destroy(server);
    return failed ? MANO_EXIT_CODE_FAILED : MANO_EXIT_CODE_COMPLETED;
}

bool mano_launcher_run_loading_splash(mano_app_t *app, mano_renderer_t *gpu,
                                      mano_context_t *ui, bool migrated) {
    SDL_Window *window = mano_app_window(app);

    mano_context_begin_font_prebake(ui);

    // Both slow stages already live on disk, so showing one frame of a bar
    // that cannot move is worse than showing none: the menu fades in from
    // black instead of the splash ever appearing. A migration that this
    // launch performed still deserves its label, so it forces the screen to
    // show.
    if (!migrated && !mano_renderer_shader_cache_pending(gpu) &&
        mano_context_font_prebake_cached(ui)) {
        mano_context_finish_splash(ui);
        return true;
    }

    const bool shader_phase = mano_renderer_shader_cache_pending(gpu);
    bool showing = true;
    const uint64_t started = SDL_GetTicks();

    mano_context_begin_splash_text(ui);

    while (showing) {
        SDL_Event event = {0};

        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT ||
                event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
                return false;
            }
        }

        int width = 0;
        int height = 0;
        SDL_GetWindowSize(window, &width, &height);

        if (width <= 0 || height <= 0) {
            SDL_Delay(1U);
            continue;
        }

        int pixel_width = width;
        int pixel_height = height;
        SDL_GetWindowSizeInPixels(window, &pixel_width, &pixel_height);

        mano_context_advance_font_prebake(ui,
                                          MANO_LAUNCHER_FONT_BAKE_BUDGET_US);

        const bool migrating = migrated && (SDL_GetTicks() - started) <
                                               MANO_LAUNCHER_MIGRATE_HOLD_MS;

        const bool shaders_pending = mano_renderer_shader_cache_pending(gpu);
        const bool fonts_pending = mano_context_font_prebake_pending(ui);
        const bool rest_pending = shaders_pending || fonts_pending;

        const float base = mano_launcher_loading_progress(
            gpu, shader_phase, mano_context_font_prebake_progress(ui));

        const float progress = mano_launcher_combined_progress(
            migrated, migrating, rest_pending, base);

        const bool done = !migrating && !rest_pending;

        showing = mano_context_splash_frame_loose(
            ui, width, height, pixel_width, pixel_height,
            mano_launcher_splash_stage(migrating, shaders_pending), progress,
            done);

        if (shaders_pending) {
            (void)mano_renderer_shader_cache_advance(gpu);
        }
    }

    mano_context_finish_splash(ui);
    return true;
}

static int mano_launcher_drive_windowed(const mano_launcher_t *launcher,
                                        const mano_command_line_t *args) {
    const char *title_key = "gameTitle";

    const char *title =
        mano_locale_tr(mano_locale_instance(), title_key, strlen(title_key));

    const mano_app_config_t app_config = {
        .title = title != NULL ? title : "",
        .width = 1280,
        .height = 720,
        .vsync = true,
    };

    mano_app_t *app = NULL;

    if (mano_app_create(&app_config, &app) != MANO_OK) {
        mano_log_message_args(MANO_LOG_LEVEL_ERROR, "logUnexpectedError",
                              SDL_GetError());

        return MANO_EXIT_CODE_FAILED;
    }

    if (args->clear_cache) {
        mano_cache_clear();
    }

    const mano_renderer_config_t gpu_config = {
        .window = mano_app_window(app),
        .vsync = app_config.vsync,
    };

    mano_renderer_t *gpu = NULL;

    if (mano_renderer_create(&gpu_config, &gpu) != MANO_OK) {
        mano_log_message_args(MANO_LOG_LEVEL_ERROR, "logUnexpectedError",
                              SDL_GetError());

        mano_app_destroy(app);
        return MANO_EXIT_CODE_FAILED;
    }

    mano_context_t *ui = mano_context_create(gpu);

    if (ui == NULL) {
        mano_log_message_args(MANO_LOG_LEVEL_ERROR, "logUnexpectedError",
                              "UI context");

        mano_renderer_destroy(gpu);
        mano_app_destroy(app);
        return MANO_EXIT_CODE_FAILED;
    }

#ifdef __ANDROID__
    (void)SDL_SetWindowFullscreen(mano_app_window(app), true);
#endif

    if (!mano_launcher_run_loading_splash(app, gpu, ui, launcher->migrated)) {
        mano_context_destroy(ui);
        mano_renderer_destroy(gpu);
        mano_app_destroy(app);
        return MANO_EXIT_CODE_COMPLETED;
    }

    mano_audio_t *audio = NULL;

    if (mano_audio_create(&audio) != MANO_OK) {
        mano_log_message_args(MANO_LOG_LEVEL_ERROR, "logUnexpectedError",
                              "audio device");

        mano_context_destroy(ui);
        mano_renderer_destroy(gpu);
        mano_app_destroy(app);
        return MANO_EXIT_CODE_FAILED;
    }

    mano_audio_set_rule(audio, mano_play_make_voice_rule());

    const mano_game_config_t game_config = {
        .app = app,
        .gpu = gpu,
        .ui = ui,
        .audio = audio,
        .version = MANO_PROJECT_VERSION,
    };

    mano_game_t *game = mano_game_create();

    if (game == NULL) {
        mano_log_message_args(MANO_LOG_LEVEL_ERROR, "logUnexpectedError",
                              "game startup");

        mano_audio_destroy(audio);
        mano_context_destroy(ui);
        mano_renderer_destroy(gpu);
        mano_app_destroy(app);
        return MANO_EXIT_CODE_FAILED;
    }

    // The wiring installs the hooks the game reads while configuring its
    // services, so it has to exist before the game is configured.
    mano_game_wiring_t *wiring = mano_game_wiring_create(game);

    if (wiring == NULL) {
        mano_log_message_args(MANO_LOG_LEVEL_ERROR, "logUnexpectedError",
                              "game wiring");

        mano_game_destroy(game);
        mano_audio_destroy(audio);
        mano_context_destroy(ui);
        mano_renderer_destroy(gpu);
        mano_app_destroy(app);
        return MANO_EXIT_CODE_FAILED;
    }

    if (!mano_game_configure(game, &game_config)) {
        mano_log_message_args(MANO_LOG_LEVEL_ERROR, "logUnexpectedError",
                              "game startup");

        mano_game_destroy(game);
        mano_game_wiring_destroy(wiring);
        mano_audio_destroy(audio);
        mano_context_destroy(ui);
        mano_renderer_destroy(gpu);
        mano_app_destroy(app);
        return MANO_EXIT_CODE_FAILED;
    }

    // A control event from before the event queue exists cannot raise
    // SDL_EVENT_QUIT, so it is honoured here instead of being dropped.
    if (mano_console_host_interrupted(launcher->console)) {
        mano_game_destroy(game);
        mano_game_wiring_destroy(wiring);
        mano_audio_destroy(audio);
        mano_context_destroy(ui);
        mano_renderer_destroy(gpu);
        mano_app_destroy(app);
        return MANO_EXIT_CODE_COMPLETED;
    }

    mano_launcher_session_t session = {game, wiring};

    const mano_app_callbacks_t callbacks = {
        .user = &session,
        .on_event = mano_launcher_on_event,
        .on_update = mano_launcher_on_update,
        .on_draw = mano_launcher_on_draw,
    };

    mano_app_run(app, &callbacks);

    mano_game_destroy(game);
    mano_game_wiring_destroy(wiring);
    mano_audio_destroy(audio);
    mano_context_destroy(ui);
    mano_renderer_destroy(gpu);
    mano_app_destroy(app);
    return MANO_EXIT_CODE_COMPLETED;
}

int mano_launcher_run_windowed(const mano_launcher_t *launcher,
                               const mano_command_line_t *args) {
    if (launcher == NULL || args == NULL) {
        return MANO_EXIT_CODE_FAILED;
    }

    return mano_launcher_drive_windowed(launcher, args);
}

int mano_launcher_run_headless(const mano_launcher_t *launcher,
                               const mano_command_line_t *args) {
    if (launcher == NULL || args == NULL) {
        return MANO_EXIT_CODE_FAILED;
    }

    if (!SDL_Init(SDL_INIT_EVENTS)) {
        mano_log_message_args(MANO_LOG_LEVEL_ERROR, "cliSdlInitFailed",
                              SDL_GetError());

        SDL_Quit();
        return MANO_EXIT_CODE_FAILED;
    }

    const int result = args->mode == MANO_LAUNCH_MODE_IMPORT
                           ? mano_launcher_run_import(args->argument)
                           : mano_launcher_run_map(launcher, args->argument);

    SDL_Quit();
    return result;
}

mano_launcher_t *mano_launcher_create(mano_console_host_t *console,
                                      bool migrated) {
    mano_launcher_t *launcher = calloc(1U, sizeof(mano_launcher_t));

    if (launcher != NULL) {
        launcher->console = console;
        launcher->migrated = migrated;
    }

    return launcher;
}

void mano_launcher_destroy(mano_launcher_t *launcher) { free(launcher); }
