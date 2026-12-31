#include "manotete/tools/embed/json.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef enum mano_embed_json_value_kind {
    MANO_EMBED_JSON_VALUE_STRING,
    MANO_EMBED_JSON_VALUE_OTHER
} mano_embed_json_value_kind_t;

typedef struct mano_embed_json_entry_span {
    size_t key_offset;
    size_t value_offset;
    size_t value_size;
    mano_embed_json_value_kind_t kind;
} mano_embed_json_entry_span_t;

typedef struct mano_embed_json_parser {
    const char *cursor;
    const char *end;
    char *buffer;
    size_t size;
    size_t capacity;
    mano_embed_json_entry_span_t *entries;
    size_t count;
    size_t entry_capacity;
    unsigned depth;
    size_t pending_value_offset;
    size_t pending_value_size;
    mano_embed_json_status_t status;
} mano_embed_json_parser_t;

static void buffer_put(mano_embed_json_parser_t *parser, char byte) {
    if (parser->status != MANO_EMBED_JSON_OK) {
        return;
    }

    if (parser->size + 1U > parser->capacity) {
        const size_t capacity =
            parser->capacity == 0U ? 256U : parser->capacity * 2U;

        char *grown = realloc(parser->buffer, capacity);

        if (grown == NULL) {
            parser->status = MANO_EMBED_JSON_ALLOC;
            return;
        }

        parser->buffer = grown;
        parser->capacity = capacity;
    }

    parser->buffer[parser->size++] = byte;
}

static void skip_space(mano_embed_json_parser_t *parser) {
    while (parser->cursor < parser->end &&
           (*parser->cursor == ' ' || *parser->cursor == '\t' ||
            *parser->cursor == '\n' || *parser->cursor == '\r')) {
        ++parser->cursor;
    }
}

static int take(mano_embed_json_parser_t *parser, char expected) {
    if (parser->cursor < parser->end && *parser->cursor == expected) {
        ++parser->cursor;
        return 1;
    }

    return 0;
}

static void append_utf8(mano_embed_json_parser_t *parser, uint32_t code) {
    if (code < 0x80U) {
        buffer_put(parser, (char)code);
    } else if (code < 0x800U) {
        buffer_put(parser, (char)(0xC0U | (code >> 6U)));
        buffer_put(parser, (char)(0x80U | (code & 0x3FU)));
    } else if (code < 0x10000U) {
        buffer_put(parser, (char)(0xE0U | (code >> 12U)));
        buffer_put(parser, (char)(0x80U | ((code >> 6U) & 0x3FU)));
        buffer_put(parser, (char)(0x80U | (code & 0x3FU)));
    } else {
        buffer_put(parser, (char)(0xF0U | (code >> 18U)));
        buffer_put(parser, (char)(0x80U | ((code >> 12U) & 0x3FU)));
        buffer_put(parser, (char)(0x80U | ((code >> 6U) & 0x3FU)));
        buffer_put(parser, (char)(0x80U | (code & 0x3FU)));
    }
}

static uint32_t take_hex4(mano_embed_json_parser_t *parser) {
    uint32_t value = 0U;

    for (unsigned index = 0U; index < 4U; ++index) {
        if (parser->cursor >= parser->end) {
            parser->status = MANO_EMBED_JSON_PARSE;
            return 0U;
        }

        const char digit = *parser->cursor++;
        value <<= 4U;

        if (digit >= '0' && digit <= '9') {
            value |= (uint32_t)(digit - '0');
        } else if (digit >= 'a' && digit <= 'f') {
            value |= (uint32_t)(digit - 'a' + 10);
        } else if (digit >= 'A' && digit <= 'F') {
            value |= (uint32_t)(digit - 'A' + 10);
        } else {
            parser->status = MANO_EMBED_JSON_PARSE;
            return value;
        }
    }

    return value;
}

// Strings are interned into the parser's character buffer; the caller keeps
// the returned offset, not a pointer, so growth cannot invalidate it.
static size_t parse_string(mano_embed_json_parser_t *parser) {
    const size_t start = parser->size;

    if (!take(parser, '"')) {
        parser->status = MANO_EMBED_JSON_PARSE;
        return start;
    }

    for (;;) {
        if (parser->cursor >= parser->end) {
            parser->status = MANO_EMBED_JSON_PARSE;
            return start;
        }

        const char byte = *parser->cursor++;

        if (byte == '"') {
            buffer_put(parser, '\0');
            return start;
        }

        if ((unsigned char)byte < 0x20U) {
            parser->status = MANO_EMBED_JSON_PARSE;
            return start;
        }

        if (byte != '\\') {
            buffer_put(parser, byte);
            continue;
        }

        if (parser->cursor >= parser->end) {
            parser->status = MANO_EMBED_JSON_PARSE;
            return start;
        }

        const char escape = *parser->cursor++;

        switch (escape) {
        case '"':
            buffer_put(parser, '"');
            break;
        case '\\':
            buffer_put(parser, '\\');
            break;
        case '/':
            buffer_put(parser, '/');
            break;
        case 'b':
            buffer_put(parser, '\b');
            break;
        case 'f':
            buffer_put(parser, '\f');
            break;
        case 'n':
            buffer_put(parser, '\n');
            break;
        case 'r':
            buffer_put(parser, '\r');
            break;
        case 't':
            buffer_put(parser, '\t');
            break;

        case 'u': {
            uint32_t code = take_hex4(parser);

            if (parser->status != MANO_EMBED_JSON_OK) {
                return start;
            }

            // Surrogate pairs combine into one scalar; a lone surrogate
            // keeps its own value, which encodes back to invalid UTF-8 the
            // locale validation then refuses.
            if (code >= 0xD800U && code <= 0xDBFFU &&
                parser->end - parser->cursor >= 2U &&
                parser->cursor[0] == '\\' && parser->cursor[1] == 'u') {
                parser->cursor += 2U;

                const uint32_t low = take_hex4(parser);

                if (parser->status != MANO_EMBED_JSON_OK) {
                    return start;
                }

                if (low >= 0xDC00U && low <= 0xDFFFU) {
                    code =
                        0x10000U + ((code - 0xD800U) << 10U) + (low - 0xDC00U);
                }
            }

            append_utf8(parser, code);
            break;
        }
        default:
            parser->status = MANO_EMBED_JSON_PARSE;
            return start;
        }
    }
}

static void parse_value(mano_embed_json_parser_t *parser);

static void record_entry(mano_embed_json_parser_t *parser, size_t key_offset,
                         size_t value_offset, size_t value_size) {
    if (parser->count + 1U > parser->entry_capacity) {
        const size_t capacity =
            parser->entry_capacity == 0U ? 64U : parser->entry_capacity * 2U;

        mano_embed_json_entry_span_t *grown =
            realloc(parser->entries, capacity * sizeof(*grown));

        if (grown == NULL) {
            parser->status = MANO_EMBED_JSON_ALLOC;
            return;
        }

        parser->entries = grown;
        parser->entry_capacity = capacity;
    }

    parser->entries[parser->count++] = (mano_embed_json_entry_span_t){
        key_offset, value_offset, value_size, MANO_EMBED_JSON_VALUE_STRING};
}

static void parse_object(mano_embed_json_parser_t *parser) {
    skip_space(parser);

    if (!take(parser, '{')) {
        parser->status = MANO_EMBED_JSON_PARSE;
        return;
    }

    ++parser->depth;
    skip_space(parser);

    if (take(parser, '}')) {
        --parser->depth;
        return;
    }

    for (;;) {
        const size_t key_offset = parse_string(parser);

        if (parser->status != MANO_EMBED_JSON_OK) {
            return;
        }

        skip_space(parser);

        if (!take(parser, ':')) {
            parser->status = MANO_EMBED_JSON_PARSE;
            return;
        }

        skip_space(parser);

        parse_value(parser);

        if (parser->status != MANO_EMBED_JSON_OK) {
            return;
        }

        // The top level rejects duplicate keys the way the reference
        // reader's object_pairs_hook does.
        if (parser->depth == 1U) {
            for (size_t index = 0U; index < parser->count; ++index) {
                if (strcmp(parser->buffer + parser->entries[index].key_offset,
                           parser->buffer + key_offset) == 0) {
                    parser->status = MANO_EMBED_JSON_DUPLICATE;
                    return;
                }
            }
        }

        if (parser->depth == 1U) {
            record_entry(parser, key_offset, parser->pending_value_offset,
                         parser->pending_value_size);
        }

        if (parser->status != MANO_EMBED_JSON_OK) {
            return;
        }

        skip_space(parser);

        if (take(parser, ',')) {
            skip_space(parser);
            continue;
        }

        if (take(parser, '}')) {
            --parser->depth;
            return;
        }

        parser->status = MANO_EMBED_JSON_PARSE;
        return;
    }
}

static void parse_value(mano_embed_json_parser_t *parser) {
    skip_space(parser);

    if (parser->cursor >= parser->end) {
        parser->status = MANO_EMBED_JSON_PARSE;
        return;
    }

    if (*parser->cursor == '"') {
        const size_t value_offset = parse_string(parser);

        if (parser->status == MANO_EMBED_JSON_OK && parser->depth == 1U) {
            // The value just parsed sits directly before its terminator;
            // remember it for the pair the enclosing object records next.
            parser->pending_value_offset = value_offset;
            parser->pending_value_size = parser->size - value_offset - 1U;
        }

        return;
    }

    if (*parser->cursor == '{') {
        parse_object(parser);
        return;
    }

    parser->status = MANO_EMBED_JSON_SHAPE;
}

mano_embed_json_status_t
mano_embed_json_parse_file(const char *path,
                           mano_embed_json_document_t *document) {
    document->entries = NULL;
    document->count = 0U;
    document->buffer = NULL;

    FILE *stream = fopen(path, "rb");

    if (stream == NULL) {
        return MANO_EMBED_JSON_IO;
    }

    size_t size = 0U;
    char *raw = NULL;

    for (;;) {
        const size_t chunk = 65536U;
        char *grown = realloc(raw, size + chunk + 1U);

        if (grown == NULL) {
            free(raw);
            (void)fclose(stream);
            return MANO_EMBED_JSON_ALLOC;
        }

        raw = grown;
        size += fread(raw + size, 1U, chunk, stream);

        if (ferror(stream) != 0) {
            free(raw);
            (void)fclose(stream);
            return MANO_EMBED_JSON_IO;
        }

        if (size == 0U || size % chunk != 0U) {
            break;
        }
    }

    (void)fclose(stream);

    raw[size] = '\0';

    mano_embed_json_parser_t parser;
    memset(&parser, 0, sizeof(parser));
    parser.cursor = raw;
    parser.end = raw + size;

    // A leading UTF-8 BOM is skipped the way encoding="utf-8-sig" does.
    if (size >= 3U && (unsigned char)raw[0] == 0xEFU &&
        (unsigned char)raw[1] == 0xBBU && (unsigned char)raw[2] == 0xBFU) {
        parser.cursor += 3U;
    }

    parse_object(&parser);

    if (parser.status == MANO_EMBED_JSON_OK) {
        skip_space(&parser);

        if (parser.cursor != parser.end) {
            parser.status = MANO_EMBED_JSON_PARSE;
        }
    }

    if (parser.status == MANO_EMBED_JSON_OK) {
        document->count = parser.count;
        document->buffer = parser.buffer;
        document->entries = malloc(parser.count * sizeof(*document->entries));

        if (document->entries == NULL) {
            parser.status = MANO_EMBED_JSON_ALLOC;
        } else {
            for (size_t index = 0U; index < parser.count; ++index) {
                document->entries[index].key =
                    parser.buffer + parser.entries[index].key_offset;

                document->entries[index].value =
                    parser.buffer + parser.entries[index].value_offset;

                document->entries[index].value_size =
                    parser.entries[index].value_size;
            }
        }
    }

    free(parser.entries);
    free(raw);

    if (parser.status != MANO_EMBED_JSON_OK) {
        free(document->entries);
        free(document->buffer);
        document->entries = NULL;
        document->count = 0U;
        document->buffer = NULL;
    }

    return parser.status;
}

void mano_embed_json_document_free(mano_embed_json_document_t *document) {
    free(document->entries);
    free(document->buffer);
    document->entries = NULL;
    document->count = 0U;
    document->buffer = NULL;
}
