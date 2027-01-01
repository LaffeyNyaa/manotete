#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/json.h"
#include "manotete/engine/core/utf8.h"

// The limit matches the parser's, so every tree a caller can build stays
// readable.
static const size_t MAX_DEPTH = 256U;

static const char HEX_DIGITS[] = "0123456789abcdef";

// A writer over a caller-provided block that grows by doubling; the block is
// handed to the caller on success and released on failure.
typedef struct {
    char *data;
    size_t size;
    size_t capacity;
    mano_status_t status;
} json_writer;

static bool writer_reserve(json_writer *writer, size_t extra) {
    if (writer->status != MANO_OK) {
        return false;
    }

    if (writer->capacity - writer->size > extra) {
        return true;
    }

    size_t capacity = writer->capacity == 0U ? 64U : writer->capacity;

    while (capacity - writer->size <= extra) {
        if (capacity > SIZE_MAX / 2U) {
            writer->status = MANO_ERR_ALLOC;
            return false;
        }

        capacity *= 2U;
    }

    char *grown = realloc(writer->data, capacity);

    if (grown == NULL) {
        writer->status = MANO_ERR_ALLOC;
        return false;
    }

    writer->data = grown;
    writer->capacity = capacity;
    return true;
}

// writer_reserve stays bool because it is a sticky-failure guard: it reports
// whether the writer still has capacity, and the writer's own `status` field
// already carries the error.

static void writer_put(json_writer *writer, const char *data, size_t size) {
    if (!writer_reserve(writer, size)) {
        return;
    }

    memcpy(writer->data + writer->size, data, size);
    writer->size += size;
}

static void writer_put_byte(json_writer *writer, char character) {
    if (!writer_reserve(writer, 1U)) {
        return;
    }

    writer->data[writer->size++] = character;
}

// A UTF-8 string is valid when every sequence decodes strictly: the decoder
// reports malformed input as U+FFFD with length one, which a genuine three-byte
// U+FFFD never produces.
static bool utf8_valid(const char *text, size_t size) {
    size_t offset = 0U;

    while (offset < size) {
        const mano_utf8_codepoint_t point =
            mano_utf8_decode(text, size, offset);

        if (point.code == 0xFFFDU && point.length == 1U) {
            return false;
        }

        offset += point.length;
    }

    return true;
}

// The escapes JSON names with one letter; a control byte without a name takes
// the `\u00XX` form.
static const char *short_escape(unsigned char byte) {
    switch (byte) {
    case '"':
        return "\\\"";
    case '\\':
        return "\\\\";
    case '\b':
        return "\\b";
    case '\f':
        return "\\f";
    case '\n':
        return "\\n";
    case '\r':
        return "\\r";
    case '\t':
        return "\\t";
    default:
        return NULL;
    }
}

static void write_escaped_byte(json_writer *writer, unsigned char byte) {
    const char *escape = short_escape(byte);

    if (escape != NULL) {
        writer_put(writer, escape, 2U);
        return;
    }

    if (byte >= 0x20U) {
        writer_put_byte(writer, (char)byte);
        return;
    }

    const char named[6] = {
        '\\', 'u', '0', '0', HEX_DIGITS[byte >> 4U], HEX_DIGITS[byte & 0x0FU]};

    writer_put(writer, named, 6U);
}

static void write_string(json_writer *writer, const char *text, size_t size) {
    if (text == NULL && size != 0U) {
        writer->status = MANO_ERR_INVALID;
        return;
    }

    if (!utf8_valid(text, size)) {
        writer->status = MANO_ERR_INVALID;
        return;
    }

    writer_put_byte(writer, '"');

    for (size_t index = 0U; index < size; ++index) {
        write_escaped_byte(writer, (unsigned char)text[index]);
    }

    writer_put_byte(writer, '"');
}

static void write_value(json_writer *writer, const mano_json_t *value,
                        size_t depth);

// Writes every child of `value`, separated by commas, and closes the bracket.
static void write_container(json_writer *writer, const mano_json_t *value,
                            size_t depth, bool is_object) {
    writer_put_byte(writer, is_object ? '{' : '[');

    bool first = true;

    for (const mano_json_t *child = value->child; child != NULL;
         child = child->next) {
        if (!first) {
            writer_put_byte(writer, ',');
        }

        first = false;

        if (is_object) {
            write_string(writer, child->key, child->key_size);
            writer_put_byte(writer, ':');
        }

        write_value(writer, child, depth + 1U);
    }

    writer_put_byte(writer, is_object ? '}' : ']');
}

static void write_value(json_writer *writer, const mano_json_t *value,
                        size_t depth) {
    if (value == NULL) {
        writer->status = MANO_ERR_INVALID;
        return;
    }

    if (depth > MAX_DEPTH) {
        writer->status = MANO_ERR_RANGE;
        return;
    }

    switch (value->kind) {
    case MANO_JSON_NULL:
        writer_put(writer, "null", 4U);
        return;
    case MANO_JSON_BOOL:
        if (value->value.boolean) {
            writer_put(writer, "true", 4U);
        } else {
            writer_put(writer, "false", 5U);
        }

        return;

    case MANO_JSON_NUMBER: {
        const mano_text_result_t formatted =
            mano_json_number_format(value->value.number);

        if (formatted.status != MANO_OK) {
            writer->status = formatted.status;
            return;
        }

        writer_put(writer, formatted.text, strlen(formatted.text));
        free(formatted.text);
        return;
    }
    case MANO_JSON_STRING:
        write_string(writer, value->text, value->text_size);
        return;
    case MANO_JSON_ARRAY:
        write_container(writer, value, depth, false);
        return;
    case MANO_JSON_OBJECT:
        write_container(writer, value, depth, true);
        return;
    }

    writer->status = MANO_ERR_INVALID;
}

mano_text_result_t mano_json_dump(const mano_json_t *value) {
    json_writer writer = {NULL, 0U, 0U, MANO_OK};

    if (value == NULL) {
        return (mano_text_result_t){MANO_ERR_INVALID, NULL};
    }

    write_value(&writer, value, 0U);

    if (writer.status != MANO_OK) {
        free(writer.data);
        return (mano_text_result_t){writer.status, NULL};
    }

    char *text = realloc(writer.data, writer.size + 1U);

    if (text == NULL) {
        free(writer.data);
        return (mano_text_result_t){MANO_ERR_ALLOC, NULL};
    }

    text[writer.size] = '\0';
    return (mano_text_result_t){MANO_OK, text};
}
