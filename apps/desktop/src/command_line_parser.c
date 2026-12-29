#include "manotete/apps/command_line_parser.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/apps/command_line.h"
#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"

struct mano_command_line_parser {
    mano_command_line_t parsed;
};

void mano_command_line_clear(mano_command_line_t *command_line) {
    if (command_line == NULL) {
        return;
    }

    free(command_line->argument);
    command_line->argument = NULL;
    command_line->mode = MANO_LAUNCH_MODE_WINDOWED;
    command_line->clear_shader_cache = false;
}

static bool option_value(int argc, char *argv[], int index, const char **out) {
    if (index + 1 < argc) {
        const char *next = argv[index + 1];

        if (next != NULL && next[0] != '\0' && strncmp(next, "--", 2U) != 0) {
            *out = next;
            return true;
        }
    }

    mano_log_message_args(MANO_LOG_LEVEL_ERROR, "cliMissingValue",
                          argv[index] != NULL ? argv[index] : "");

    return false;
}

static void report_unknown(const char *argument) {
    mano_log_message_args(MANO_LOG_LEVEL_ERROR, "cliUnknownArgument", argument);
    mano_log_message(MANO_LOG_LEVEL_ERROR, "cliSupportedArguments");
}

static mano_status_t choose_mode(mano_command_line_t *parsed,
                                 mano_launch_mode_t mode, const char *flag,
                                 const char *value) {
    if (parsed->mode != MANO_LAUNCH_MODE_WINDOWED) {
        mano_log_message_args(MANO_LOG_LEVEL_ERROR, "cliConflictArgument",
                              flag);

        return MANO_ERR_PARSE;
    }

    const size_t size = strlen(value);
    char *owned = malloc(size + 1U);

    if (owned == NULL) {
        return MANO_ERR_ALLOC;
    }

    memcpy(owned, value, size + 1U);
    parsed->mode = mode;
    parsed->argument = owned;
    return MANO_OK;
}

mano_command_line_parser_t *mano_command_line_parser_create(void) {
    mano_command_line_parser_t *parser =
        calloc(1U, sizeof(mano_command_line_parser_t));

    if (parser != NULL) {
        parser->parsed.mode = MANO_LAUNCH_MODE_WINDOWED;
    }

    return parser;
}

void mano_command_line_parser_destroy(mano_command_line_parser_t *parser) {
    if (parser == NULL) {
        return;
    }

    mano_command_line_clear(&parser->parsed);
    free(parser);
}

mano_status_t mano_command_line_parser_parse(mano_command_line_parser_t *parser,
                                             int argc, char *argv[],
                                             mano_command_line_t *out) {
    if (parser == NULL || out == NULL || (argc > 0 && argv == NULL)) {
        return MANO_ERR_INVALID;
    }

    mano_command_line_clear(&parser->parsed);

    for (int index = 1; index < argc; ++index) {
        const char *argument = argv[index];

        if (argument == NULL) {
            continue;
        }

        if (strcmp(argument, "--no-shader-cache") == 0) {
            parser->parsed.clear_shader_cache = true;
            continue;
        }

        if (strcmp(argument, "--import") == 0 ||
            strcmp(argument, "--map") == 0) {
            const char *value = NULL;

            if (!option_value(argc, argv, index, &value)) {
                mano_command_line_clear(&parser->parsed);
                return MANO_ERR_PARSE;
            }

            const mano_launch_mode_t mode = strcmp(argument, "--import") == 0
                                                ? MANO_LAUNCH_MODE_IMPORT
                                                : MANO_LAUNCH_MODE_MAP;

            const mano_status_t chosen =
                choose_mode(&parser->parsed, mode, argument, value);

            if (chosen != MANO_OK) {
                mano_command_line_clear(&parser->parsed);
                return chosen;
            }

            ++index;
            continue;
        }

        report_unknown(argument);
        mano_command_line_clear(&parser->parsed);
        return MANO_ERR_PARSE;
    }

    *out = parser->parsed;

    parser->parsed =
        (mano_command_line_t){MANO_LAUNCH_MODE_WINDOWED, NULL, false};

    return MANO_OK;
}
