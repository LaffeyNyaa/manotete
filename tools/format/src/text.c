#include "manotete/tools/format/text.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
// MSVC deprecates the POSIX name of strdup.
#define mano_strdup _strdup
#else
#define mano_strdup strdup
#endif

// Reject surrogates, overlong encodings and anything above U+10FFFF.
bool mano_text_valid_utf8(const char *data, size_t size) {
    size_t index = 0;

    while (index < size) {
        unsigned char lead = (unsigned char)data[index];

        if (lead < 0x80U) {
            index++;
            continue;
        }

        size_t continuation_count = 0;
        unsigned int code_point = 0;
        unsigned int lowest = 0;

        if ((lead & 0xE0U) == 0xC0U) {
            continuation_count = 1;
            code_point = lead & 0x1FU;
            lowest = 0x80U;
        } else if ((lead & 0xF0U) == 0xE0U) {
            continuation_count = 2;
            code_point = lead & 0x0FU;
            lowest = 0x800U;
        } else if ((lead & 0xF8U) == 0xF0U) {
            continuation_count = 3;
            code_point = lead & 0x07U;
            lowest = 0x10000U;
        } else {
            return false;
        }

        if (size - index < continuation_count + 1) {
            return false;
        }

        for (size_t step = 1; step <= continuation_count; step++) {
            unsigned char next = (unsigned char)data[index + step];

            if ((next & 0xC0U) != 0x80U) {
                return false;
            }

            code_point = (code_point << 6) | (unsigned int)(next & 0x3FU);
        }

        if (code_point < lowest || code_point > 0x10FFFFU ||
            (code_point >= 0xD800U && code_point <= 0xDFFFU)) {
            return false;
        }

        index += continuation_count + 1;
    }

    return true;
}

static mano_status_t read_stream(FILE *stream, size_t max_bytes,
                                 mano_text_result_t *result) {
    size_t capacity = 65536U;
    size_t size = 0;
    char *data = malloc(capacity);

    if (!data) {
        return MANO_ERROR_OUT_OF_MEMORY;
    }

    for (;;) {
        if (size == capacity) {
            size_t grown = capacity * 2U;
            char *moved = realloc(data, grown);

            if (!moved) {
                free(data);
                return MANO_ERROR_OUT_OF_MEMORY;
            }

            data = moved;
            capacity = grown;
        }

        size_t read = fread(data + size, 1, capacity - size, stream);
        size += read;

        if (read == 0) {
            break;
        }

        if (max_bytes != 0U && size > max_bytes) {
            free(data);
            return MANO_ERROR_TOO_LARGE;
        }
    }

    if (ferror(stream)) {
        free(data);
        return MANO_ERROR_IO;
    }

    // One spare byte always exists for the terminator because the loop grew
    // whenever the buffer was full before the final short read.
    if (memchr(data, '\0', size) != NULL) {
        free(data);
        return MANO_ERROR_NOT_TEXT;
    }

    if (!mano_text_valid_utf8(data, size)) {
        free(data);
        return MANO_ERROR_INVALID_UTF8;
    }

    data[size] = '\0';
    result->text = data;
    return MANO_OK;
}

mano_status_t mano_text_read_file(const char *path, size_t max_bytes,
                                  mano_text_result_t *result) {
    result->status = MANO_OK;
    result->text = NULL;

    FILE *stream = fopen(path, "rb");

    if (!stream) {
        return MANO_ERROR_NOT_FOUND;
    }

    result->status = read_stream(stream, max_bytes, result);
    fclose(stream);
    return result->status;
}

mano_status_t mano_text_write_file(const char *path, const char *data) {
    FILE *stream = fopen(path, "wb");

    if (!stream) {
        return MANO_ERROR_IO;
    }

    size_t size = strlen(data);
    mano_status_t status = MANO_OK;

    if (fwrite(data, 1, size, stream) != size || ferror(stream)) {
        status = MANO_ERROR_IO;
    }

    if (fclose(stream) != 0 && status == MANO_OK) {
        status = MANO_ERROR_IO;
    }

    return status;
}

static bool line_is_blank(const char *line) {
    for (size_t index = 0; line[index] != '\0'; index++) {
        if (!isspace((unsigned char)line[index])) {
            return false;
        }
    }

    return true;
}

static size_t count_terminators(const char *data, size_t *crlf) {
    size_t line_feeds = 0;
    *crlf = 0;

    for (size_t index = 0; data[index] != '\0'; index++) {
        if (data[index] != '\n') {
            continue;
        }

        line_feeds++;

        if (index > 0 && data[index - 1] == '\r') {
            (*crlf)++;
        }
    }

    return line_feeds;
}

char *mano_text_fix_final_newline(const char *data) {
    if (data[0] == '\0') {
        return mano_strdup("");
    }

    size_t crlf = 0;
    size_t line_feeds = count_terminators(data, &crlf);
    const char *terminator = crlf > line_feeds - crlf ? "\r\n" : "\n";

    char **lines = NULL;
    size_t count = 0;

    if (mano_text_split_lines(data, &lines, &count) != MANO_OK) {
        return NULL;
    }

    while (count > 0 && line_is_blank(lines[count - 1])) {
        free(lines[count - 1]);
        count--;
    }

    if (count > 0) {
        size_t last = strlen(lines[count - 1]);

        while (last > 0 && lines[count - 1][last - 1] == '\r') {
            last--;
        }

        lines[count - 1][last] = '\0';
    }

    size_t total = 0;

    for (size_t index = 0; index < count; index++) {
        total += strlen(lines[index]) + 1;
    }

    size_t terminator_size = strlen(terminator);
    char *out = malloc(total + terminator_size + 1);

    if (!out) {
        for (size_t index = 0; index < count; index++) {
            free(lines[index]);
        }

        free(lines);
        return NULL;
    }

    size_t used = 0;

    for (size_t index = 0; index < count; index++) {
        if (index > 0) {
            out[used++] = '\n';
        }

        size_t size = strlen(lines[index]);
        memcpy(out + used, lines[index], size);
        used += size;
    }

    memcpy(out + used, terminator, terminator_size);
    out[used + terminator_size] = '\0';

    for (size_t index = 0; index < count; index++) {
        free(lines[index]);
    }

    free(lines);
    return out;
}

mano_status_t mano_text_split_lines(const char *text, char ***out_lines,
                                    size_t *out_count) {
    size_t count = 1;

    for (const char *cursor = text; *cursor != '\0'; cursor++) {
        if (*cursor == '\n') {
            count++;
        }
    }

    char **lines = malloc(count * sizeof(char *));

    if (!lines) {
        return MANO_ERROR_OUT_OF_MEMORY;
    }

    size_t index = 0;
    const char *start = text;

    for (const char *cursor = text;; cursor++) {
        if (*cursor != '\n' && *cursor != '\0') {
            continue;
        }

        size_t size = (size_t)(cursor - start);
        lines[index] = malloc(size + 1);

        if (!lines[index]) {
            for (size_t back = 0; back < index; back++) {
                free(lines[back]);
            }

            free(lines);
            return MANO_ERROR_OUT_OF_MEMORY;
        }

        memcpy(lines[index], start, size);
        lines[index][size] = '\0';
        index++;

        if (*cursor == '\0') {
            break;
        }

        start = cursor + 1;
    }

    *out_lines = lines;
    *out_count = count;
    return MANO_OK;
}
