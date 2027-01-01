#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/json.h"
#include "manotete/engine/core/utf8.h"

// The nesting limit keeps one hostile document from exhausting the C stack
// while it is parsed recursively.
static const size_t MAX_DEPTH = 256U;

// The parser's cursor over the document plus the reason it stopped.
typedef struct {
    const char *text;
    size_t size;
    size_t cursor;
    mano_status_t status;
} json_reader;

static bool at_end(const json_reader *reader) {
    return reader->cursor >= reader->size;
}

static char peek(const json_reader *reader) {
    return at_end(reader) ? '\0' : reader->text[reader->cursor];
}

static bool skip_space(json_reader *reader) {
    while (!at_end(reader)) {
        const char character = reader->text[reader->cursor];

        if (character != ' ' && character != '\t' && character != '\n' &&
            character != '\r') {
            return true;
        }

        reader->cursor += 1U;
    }

    return false;
}

static bool literal(json_reader *reader, const char *word) {
    const size_t length = strlen(word);

    if (reader->size - reader->cursor < length ||
        memcmp(reader->text + reader->cursor, word, length) != 0) {
        reader->status = MANO_ERR_PARSE;
        return false;
    }

    reader->cursor += length;
    return true;
}

// Grows `*text` so `extra` more bytes and the terminator fit past `length`,
// keeping one spare slot for the terminator every caller writes at the end.
static bool reserve_string(json_reader *reader, char **text, size_t *capacity,
                           size_t length, size_t extra) {
    if (*capacity - length > extra) {
        return true;
    }

    size_t grown_capacity = *capacity == 0U ? 16U : *capacity;

    if (length > SIZE_MAX - extra - 1U) {
        reader->status = MANO_ERR_RANGE;
        return false;
    }

    const size_t needed = length + extra + 1U;

    while (grown_capacity < needed) {
        if (grown_capacity > SIZE_MAX / 2U) {
            grown_capacity = needed;
            break;
        }

        grown_capacity *= 2U;
    }

    char *grown = realloc(*text, grown_capacity);

    if (grown == NULL) {
        reader->status = MANO_ERR_ALLOC;
        return false;
    }

    *text = grown;
    *capacity = grown_capacity;
    return true;
}

// One UTF-8 sequence is copied from the document, so a string node always
// stores valid text; a malformed sequence ends the parse.
static bool copy_utf8(json_reader *reader, char *text, size_t *length) {
    const mano_utf8_codepoint_t point =
        mano_utf8_decode(reader->text, reader->size, reader->cursor);

    if (point.code == 0xFFFDU && point.length == 1U) {
        reader->status = MANO_ERR_PARSE;
        return false;
    }

    for (size_t index = 0U; index < point.length; ++index) {
        text[(*length)++] = reader->text[reader->cursor + index];
    }

    reader->cursor += point.length;
    return true;
}

// A `\uXXXX` escape, including the surrogate pair a code point past U+FFFF
// needs.
static mano_status_t parse_escape(json_reader *reader, uint32_t *code) {
    if (reader->size - reader->cursor < 4U) {
        return MANO_ERR_PARSE;
    }

    uint32_t value = 0U;

    for (size_t index = 0U; index < 4U; ++index) {
        const char digit = reader->text[reader->cursor + index];
        uint32_t nibble = 0U;

        if (digit >= '0' && digit <= '9') {
            nibble = (uint32_t)(digit - '0');
        } else if (digit >= 'a' && digit <= 'f') {
            nibble = (uint32_t)(digit - 'a') + 10U;
        } else if (digit >= 'A' && digit <= 'F') {
            nibble = (uint32_t)(digit - 'A') + 10U;
        } else {
            return MANO_ERR_PARSE;
        }

        value = (value << 4U) | nibble;
    }

    reader->cursor += 4U;
    *code = value;
    return MANO_OK;
}

static mano_status_t parse_string(json_reader *reader, char **out,
                                  size_t *out_size) {
    if (peek(reader) != '"') {
        reader->status = MANO_ERR_PARSE;
        return MANO_ERR_PARSE;
    }

    reader->cursor += 1U;

    size_t capacity = 16U;
    char *text = malloc(capacity);
    size_t length = 0U;

    if (text == NULL) {
        reader->status = MANO_ERR_ALLOC;
        return MANO_ERR_ALLOC;
    }

    for (;;) {
        if (at_end(reader)) {
            reader->status = MANO_ERR_PARSE;
            free(text);
            return MANO_ERR_PARSE;
        }

        const char character = reader->text[reader->cursor];

        if (character == '"') {
            reader->cursor += 1U;
            break;
        }

        if (character == '\\') {
            reader->cursor += 1U;

            if (at_end(reader)) {
                reader->status = MANO_ERR_PARSE;
                free(text);
                return MANO_ERR_PARSE;
            }

            const char marker = reader->text[reader->cursor];

            reader->cursor += 1U;

            char escaped = '\0';
            uint32_t code = 0U;

            switch (marker) {
            case '"':
                escaped = '"';
                break;
            case '\\':
                escaped = '\\';
                break;
            case '/':
                escaped = '/';
                break;
            case 'b':
                escaped = '\b';
                break;
            case 'f':
                escaped = '\f';
                break;
            case 'n':
                escaped = '\n';
                break;
            case 'r':
                escaped = '\r';
                break;
            case 't':
                escaped = '\t';
                break;
            case 'u':
                if (parse_escape(reader, &code) != MANO_OK) {
                    reader->status = MANO_ERR_PARSE;
                    free(text);
                    return MANO_ERR_PARSE;
                }

                // A high surrogate pairs with the low one that follows it;
                // a lone surrogate becomes U+FFFD so the stored text stays
                // encodable.
                if (code >= 0xD800U && code <= 0xDBFFU) {
                    uint32_t low = 0U;

                    if (reader->size - reader->cursor >= 6U &&
                        reader->text[reader->cursor] == '\\' &&
                        reader->text[reader->cursor + 1U] == 'u') {
                        reader->cursor += 2U;

                        if (parse_escape(reader, &low) != MANO_OK) {
                            reader->status = MANO_ERR_PARSE;
                            free(text);
                            return MANO_ERR_PARSE;
                        }
                    }

                    code = low >= 0xDC00U && low <= 0xDFFFU
                               ? 0x10000U + ((code - 0xD800U) << 10U) +
                                     (low - 0xDC00U)
                               : 0xFFFDU;
                } else if (code >= 0xDC00U && code <= 0xDFFFU) {
                    code = 0xFFFDU;
                }

                if (!reserve_string(reader, &text, &capacity, length, 4U)) {
                    free(text);
                    return false;
                }

                length += mano_utf8_encode(code, text + length);
                continue;
            default:
                reader->status = MANO_ERR_PARSE;
                free(text);
                return MANO_ERR_PARSE;
            }

            if (!reserve_string(reader, &text, &capacity, length, 1U)) {
                free(text);
                return false;
            }

            text[length++] = escaped;
            continue;
        }

        if ((unsigned char)character < 0x20U) {
            reader->status = MANO_ERR_PARSE;
            free(text);
            return MANO_ERR_PARSE;
        }

        if (!reserve_string(reader, &text, &capacity, length, 4U)) {
            free(text);
            return false;
        }

        if (!copy_utf8(reader, text, &length)) {
            free(text);
            return false;
        }
    }

    text[length] = '\0';
    *out = text;

    if (out_size != NULL) {
        *out_size = length;
    }

    return MANO_OK;
}

static mano_json_t *parse_value(json_reader *reader, size_t depth);

static mano_json_t *parse_array(json_reader *reader, size_t depth) {
    reader->cursor += 1U;

    mano_json_t *array = mano_json_create_array();
    mano_json_t *tail = NULL;

    if (array == NULL) {
        reader->status = MANO_ERR_ALLOC;
        return NULL;
    }

    skip_space(reader);

    if (peek(reader) == ']') {
        reader->cursor += 1U;
        return array;
    }

    for (;;) {
        mano_json_t *element = parse_value(reader, depth + 1U);

        if (element == NULL) {
            mano_json_destroy(array);
            return NULL;
        }

        if (tail == NULL) {
            array->child = element;
        } else {
            tail->next = element;
        }

        tail = element;

        skip_space(reader);

        if (peek(reader) == ',') {
            reader->cursor += 1U;
            continue;
        }

        if (peek(reader) == ']') {
            reader->cursor += 1U;
            return array;
        }

        reader->status = MANO_ERR_PARSE;
        mano_json_destroy(array);
        return NULL;
    }
}

static mano_json_t *parse_object(json_reader *reader, size_t depth) {
    reader->cursor += 1U;

    mano_json_t *object = mano_json_create_object();

    if (object == NULL) {
        reader->status = MANO_ERR_ALLOC;
        return NULL;
    }

    skip_space(reader);

    if (peek(reader) == '}') {
        reader->cursor += 1U;
        return object;
    }

    for (;;) {
        char *key = NULL;
        size_t key_size = 0U;

        skip_space(reader);

        if (parse_string(reader, &key, &key_size) != MANO_OK) {
            mano_json_destroy(object);
            return NULL;
        }

        skip_space(reader);

        if (peek(reader) != ':') {
            free(key);
            reader->status = MANO_ERR_PARSE;
            mano_json_destroy(object);
            return NULL;
        }

        reader->cursor += 1U;

        mano_json_t *member = parse_value(reader, depth + 1U);

        if (member == NULL) {
            free(key);
            mano_json_destroy(object);
            return NULL;
        }

        const mano_status_t status =
            mano_json_set(object, key, key_size, member);

        free(key);

        if (status != MANO_OK) {
            reader->status = status;
            mano_json_destroy(member);
            mano_json_destroy(object);
            return NULL;
        }

        skip_space(reader);

        if (peek(reader) == ',') {
            reader->cursor += 1U;
            continue;
        }

        if (peek(reader) == '}') {
            reader->cursor += 1U;
            return object;
        }

        reader->status = MANO_ERR_PARSE;
        mano_json_destroy(object);
        return NULL;
    }
}

// A number runs until a byte that can no longer belong to it; the range and
// grammar are then checked by the shared number reader.
static mano_json_t *parse_number(json_reader *reader) {
    const size_t start = reader->cursor;

    while (!at_end(reader)) {
        const char character = reader->text[reader->cursor];

        const bool body = (character >= '0' && character <= '9') ||
                          character == '-' || character == '+' ||
                          character == '.' || character == 'e' ||
                          character == 'E';

        if (!body) {
            break;
        }

        reader->cursor += 1U;
    }

    double value = 0.0;

    const mano_status_t status = mano_json_number_parse(
        reader->text + start, reader->cursor - start, &value);

    if (status != MANO_OK) {
        reader->status = status;
        return NULL;
    }

    mano_json_t *node = mano_json_create_number(value);

    if (node == NULL) {
        reader->status = MANO_ERR_ALLOC;
    }

    return node;
}

static mano_json_t *parse_value(json_reader *reader, size_t depth) {
    if (depth > MAX_DEPTH) {
        reader->status = MANO_ERR_RANGE;
        return NULL;
    }

    skip_space(reader);

    switch (peek(reader)) {
    case '{':
        return parse_object(reader, depth);
    case '[':
        return parse_array(reader, depth);

    case '"': {
        char *text = NULL;
        size_t size = 0U;

        if (parse_string(reader, &text, &size) != MANO_OK) {
            return NULL;
        }

        mano_json_t *node = mano_json_create_string(text, size);

        free(text);

        if (node == NULL) {
            reader->status = MANO_ERR_ALLOC;
        }

        return node;
    }
    case 't':
        if (!literal(reader, "true")) {
            return NULL;
        }

        return mano_json_create_bool(true);
    case 'f':
        if (!literal(reader, "false")) {
            return NULL;
        }

        return mano_json_create_bool(false);
    case 'n':
        if (!literal(reader, "null")) {
            return NULL;
        }

        return mano_json_create_null();
    default:
        break;
    }

    if (peek(reader) == '-' || (peek(reader) >= '0' && peek(reader) <= '9')) {
        return parse_number(reader);
    }

    reader->status = MANO_ERR_PARSE;
    return NULL;
}

mano_status_t mano_json_parse(const char *text, size_t size,
                              mano_json_t **out) {
    if (text == NULL || out == NULL) {
        return MANO_ERR_INVALID;
    }

    json_reader reader = {text, size, 0U, MANO_OK};
    mano_json_t *root = parse_value(&reader, 0U);

    if (root == NULL) {
        return reader.status == MANO_OK ? MANO_ERR_PARSE : reader.status;
    }

    skip_space(&reader);

    if (!at_end(&reader)) {
        mano_json_destroy(root);
        return MANO_ERR_PARSE;
    }

    *out = root;
    return MANO_OK;
}
