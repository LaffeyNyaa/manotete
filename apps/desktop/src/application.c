#include "manotete/apps/application.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/pref_migration.h"

#ifdef __ANDROID__
#include "manotete/apps/android_asset_extractor.h"
#endif

#include "manotete/apps/command_line.h"
#include "manotete/apps/command_line_parser.h"
#include "manotete/apps/console_host.h"
#include "manotete/apps/exit_code.h"
#include "manotete/apps/launcher.h"

struct mano_application {
    mano_console_host_t *console;
    mano_command_line_parser_t *parser;
};

static void begin_startup(void) {
#ifdef __ANDROID__
    SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1");

    // The SDL activity overrides the manifest orientation whenever a window
    // is created, so the landscape hint has to be set here.
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");

    mano_android_asset_extractor_t *extractor =
        mano_android_asset_extractor_create();

    if (extractor != NULL) {
        mano_android_asset_extractor_extract(extractor, MANO_PROJECT_VERSION,
                                             strlen(MANO_PROJECT_VERSION));

        mano_android_asset_extractor_destroy(extractor);
    }
#endif

    mano_locale_t *locale = mano_locale_instance();
    mano_text_result_t detected = mano_locale_detect(locale);

    if (detected.status == MANO_OK && detected.text != NULL) {
        (void)mano_locale_set_language(locale, detected.text,
                                       strlen(detected.text));
    }

    free(detected.text);

    // The migration must finish before the first log record opens the log file
    // in `<base>/logs`: a later move of the nested `logs` folder would then
    // conflict with the open file inside and never complete on Windows.
    bool migrated = false;
    (void)mano_pref_migration_run(&migrated);

    const char *language_code = mano_locale_language(locale);

    mano_log_message_args(MANO_LOG_LEVEL_INFO, "logStartup",
                          MANO_PROJECT_VERSION, SDL_GetPlatform(),
                          language_code != NULL ? language_code : "");
}

static int finish_process(const mano_application_t *application, int code) {
    mano_log_message(MANO_LOG_LEVEL_INFO, "logShutdown");
    mano_log_close();
    mano_console_host_finish_shutdown(application->console);
    return code;
}

mano_application_t *mano_application_create(void) {
    mano_application_t *application = calloc(1U, sizeof(mano_application_t));

    if (application == NULL) {
        return NULL;
    }

    application->console = mano_console_host_create();
    application->parser = mano_command_line_parser_create();

    if (application->console == NULL || application->parser == NULL) {
        mano_application_destroy(application);
        return NULL;
    }

    return application;
}

void mano_application_destroy(mano_application_t *application) {
    if (application == NULL) {
        return;
    }

    mano_command_line_parser_destroy(application->parser);
    mano_console_host_destroy(application->console);
    free(application);
}

int mano_application_run(mano_application_t *application, int argc,
                         char *const argv[]) {
    if (application == NULL) {
        return MANO_EXIT_CODE_FAILED;
    }

    mano_console_host_attach(application->console);
    begin_startup();

    bool migrated = false;
    (void)mano_pref_migration_run(&migrated);

    int result = MANO_EXIT_CODE_NOT_STARTED;
    mano_command_line_t args = {MANO_LAUNCH_MODE_WINDOWED, NULL, false};

    const mano_status_t parsed =
        mano_command_line_parser_parse(application->parser, argc, argv, &args);

    if (parsed == MANO_OK) {
        mano_launcher_t *launcher =
            mano_launcher_create(application->console, migrated);

        if (launcher != NULL) {
            result = args.mode == MANO_LAUNCH_MODE_WINDOWED
                         ? mano_launcher_run_windowed(launcher, &args)
                         : mano_launcher_run_headless(launcher, &args);

            mano_launcher_destroy(launcher);
        } else {
            mano_log_message_args(MANO_LOG_LEVEL_ERROR, "logUnexpectedError",
                                  "launcher");

            result = MANO_EXIT_CODE_FAILED;
        }

        mano_command_line_clear(&args);
    } else if (parsed != MANO_ERR_PARSE) {
        mano_log_message_args(MANO_LOG_LEVEL_ERROR, "logUnexpectedError",
                              "command line");

        result = MANO_EXIT_CODE_FAILED;
    }

    return finish_process(application, result);
}
