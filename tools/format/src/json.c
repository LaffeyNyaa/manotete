#include "manotete/tools/format/json.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
// MSVC deprecates the POSIX name of strdup.
#define mano_strdup _strdup
#else
#define mano_strdup strdup
#endif

typedef struct {
    const char *start;
    const char *cursor;
    char *error;
} json_parser_t;

static bool is_digit_char(char ch) { return ch >= '0' && ch <= '9'; }

static bool is_hex_digit_char(char ch) {
    return is_digit_char(ch) || (ch >= 'a' && ch <= 'f') ||
           (ch >= 'A' && ch <= 'F');
}

static void skip_space(json_parser_t *parser) {
    while (*parser->cursor == ' ' || *parser->cursor == '\t' ||
           *parser->cursor == '\n' || *parser->cursor == '\r') {
        parser->cursor++;
    }
}

static mano_status_t fail(json_parser_t *parser, const char *message) {
    if (parser->error == NULL) {
        char formatted[128];

        snprintf(formatted, sizeof(formatted), "%s at offset %zu", message,
                 (size_t)(parser->cursor - parser->start));

        parser->error = mano_strdup(formatted);
    }

    return MANO_ERROR_JSON;
}

static mano_status_t parse_string(json_parser_t *parser) {
    if (*parser->cursor != '"') {
        return fail(parser, "Expecting string");
    }

    parser->cursor++;

    while (*parser->cursor != '"') {
        char ch = *parser->cursor;

        if (ch == '\0') {
            return fail(parser, "Unterminated string");
        }

        if ((unsigned char)ch < 0x20U) {
            return fail(parser, "Invalid control character in string");
        }

        if (ch != '\\') {
            parser->cursor++;
            continue;
        }

        parser->cursor++;
        char escape = *parser->cursor;

        if (escape != '\0' && strchr("\"\\/bfnrt", escape) != NULL) {
            parser->cursor++;
            continue;
        }

        if (escape != 'u') {
            return fail(parser, "Invalid escape in string");
        }

        parser->cursor++;

        for (size_t digit = 0; digit < 4U; digit++) {
            if (!is_hex_digit_char(parser->cursor[digit])) {
                return fail(parser, "Invalid escape in string");
            }
        }

        parser->cursor += 4;
    }

    parser->cursor++;
    return MANO_OK;
}

static mano_status_t parse_number(json_parser_t *parser) {
    if (*parser->cursor == '-') {
        parser->cursor++;
    }

    if (!is_digit_char(parser->cursor[0])) {
        return fail(parser, "Expecting number");
    }

    if (parser->cursor[0] == '0') {
        parser->cursor++;
    } else {
        while (is_digit_char(parser->cursor[0])) {
            parser->cursor++;
        }
    }

    if (parser->cursor[0] == '.') {
        parser->cursor++;

        if (!is_digit_char(parser->cursor[0])) {
            return fail(parser, "Expecting number");
        }

        while (is_digit_char(parser->cursor[0])) {
            parser->cursor++;
        }
    }

    if (parser->cursor[0] == 'e' || parser->cursor[0] == 'E') {
        parser->cursor++;

        if (parser->cursor[0] == '+' || parser->cursor[0] == '-') {
            parser->cursor++;
        }

        if (!is_digit_char(parser->cursor[0])) {
            return fail(parser, "Expecting number");
        }

        while (is_digit_char(parser->cursor[0])) {
            parser->cursor++;
        }
    }

    return MANO_OK;
}

static mano_status_t parse_value(json_parser_t *parser);

static mano_status_t parse_container(json_parser_t *parser, char open,
                                     char close) {
    parser->cursor++;
    skip_space(parser);

    if (*parser->cursor == close) {
        parser->cursor++;
        return MANO_OK;
    }

    for (;;) {
        skip_space(parser);

        if (open == '{') {
            if (parse_string(parser) != MANO_OK) {
                return MANO_ERROR_JSON;
            }
        } else if (parse_value(parser) != MANO_OK) {
            return MANO_ERROR_JSON;
        }

        skip_space(parser);

        if (*parser->cursor == ',') {
            parser->cursor++;
            continue;
        }

        if (*parser->cursor == close) {
            parser->cursor++;
            return true;
        }

        return fail(parser, open == '{' ? "Expecting ',' or '}'"
                                        : "Expecting ',' or ']'");
    }
}

static mano_status_t parse_value(json_parser_t *parser) {
    skip_space(parser);
    char lead = parser->cursor[0];

    if (lead == '{') {
        return parse_container(parser, '{', '}');
    }

    if (lead == '[') {
        return parse_container(parser, '[', ']');
    }

    if (lead == '"') {
        return parse_string(parser);
    }

    if (strncmp(parser->cursor, "true", 4) == 0) {
        parser->cursor += 4;
        return MANO_OK;
    }

    if (strncmp(parser->cursor, "false", 5) == 0) {
        parser->cursor += 5;
        return MANO_OK;
    }

    if (strncmp(parser->cursor, "null", 4) == 0) {
        parser->cursor += 4;
        return MANO_OK;
    }

    if (lead == '-' || is_digit_char(lead)) {
        return parse_number(parser);
    }

    return fail(parser, "Expecting value");
}

mano_status_t mano_json_validate(const char *text, char **error) {
    *error = NULL;
    json_parser_t parser;
    parser.start = text;
    parser.cursor = text;
    parser.error = NULL;

    // json.loads accepts a leading byte order mark through utf-8-sig decoding.
    if ((unsigned char)parser.cursor[0] == 0xEFU &&
        (unsigned char)parser.cursor[1] == 0xBBU &&
        (unsigned char)parser.cursor[2] == 0xBFU) {
        parser.cursor += 3;
    }

    if (parse_value(&parser) != MANO_OK) {
        *error = parser.error ? parser.error : mano_strdup("invalid JSON");
        return MANO_ERROR_JSON;
    }

    skip_space(&parser);

    if (*parser.cursor != '\0') {
        parser.error = mano_strdup("Extra data");
        *error = parser.error;
        return MANO_ERROR_JSON;
    }

    return MANO_OK;
}
