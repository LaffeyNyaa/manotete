#include "manotete/engine/core/utf8.h"

#include <string.h>

static bool is_trail(uint8_t byte) { return (byte & 0xC0U) == 0x80U; }

static size_t step_bytes(const char *text, size_t size) {
    if (size == 0U) {
        return 1U;
    }

    const uint8_t lead = (uint8_t)text[0];
    size_t length = 1U;

    if (lead >= 0xF0U) {
        length = 4U;
    } else if (lead >= 0xE0U) {
        length = 3U;
    } else if (lead >= 0xC0U) {
        length = 2U;
    }

    if (size < length) {
        return 1U;
    }

    for (size_t index = 1U; index < length; ++index) {
        if (!is_trail((uint8_t)text[index])) {
            return 1U;
        }
    }

    return length;
}

size_t mano_utf8_next(const char *text, size_t size, size_t offset) {
    if (offset >= size) {
        return size;
    }

    offset += 1U;

    while (offset < size && is_trail((uint8_t)text[offset])) {
        offset += 1U;
    }

    return offset;
}

size_t mano_utf8_previous(const char *text, size_t size, size_t offset) {
    (void)size;

    if (offset == 0U) {
        return 0U;
    }

    offset -= 1U;

    while (offset > 0U && is_trail((uint8_t)text[offset])) {
        offset -= 1U;
    }

    return offset;
}

size_t mano_utf8_step(const char *text, size_t size) {
    return step_bytes(text, size);
}

static bool decode_one(const char *text, size_t size, size_t offset,
                       uint32_t *code, size_t *consumed) {
    if (offset >= size) {
        return false;
    }

    const uint8_t lead = (uint8_t)text[offset];

    if (lead < 0x80U) {
        *code = lead;
        *consumed = 1U;
        return true;
    }

    size_t length = 0U;
    uint32_t value = 0U;
    uint32_t minimum = 0U;

    if (lead >= 0xC2U && lead <= 0xDFU) {
        length = 2U;
        value = lead & 0x1FU;
        minimum = 0x80U;
    } else if (lead >= 0xE0U && lead <= 0xEFU) {
        length = 3U;
        value = lead & 0x0FU;
        minimum = 0x800U;
    } else if (lead >= 0xF0U && lead <= 0xF4U) {
        length = 4U;
        value = lead & 0x07U;
        minimum = 0x10000U;
    } else {
        return false;
    }

    if (offset + length > size) {
        return false;
    }

    for (size_t index = 1U; index < length; ++index) {
        const uint8_t byte = (uint8_t)text[offset + index];

        if (!is_trail(byte)) {
            return false;
        }

        value = (value << 6U) | (byte & 0x3FU);
    }

    if (value < minimum || value > 0x10FFFFU ||
        (value >= 0xD800U && value <= 0xDFFFU)) {
        return false;
    }

    *code = value;
    *consumed = length;
    return true;
}

mano_utf8_codepoint_t mano_utf8_decode(const char *text, size_t size,
                                       size_t offset) {
    mano_utf8_codepoint_t point = {0U, 0U};

    if (offset >= size) {
        return point;
    }

    uint32_t code = 0U;
    size_t consumed = 0U;

    if (!decode_one(text, size, offset, &code, &consumed)) {
        point.code = 0xFFFDU;
        point.length = 1U;
        return point;
    }

    point.code = code;
    point.length = consumed;
    return point;
}

size_t mano_utf8_count(const char *text, size_t size) {
    size_t count = 0U;
    size_t cursor = 0U;

    while (cursor < size) {
        cursor += step_bytes(text + cursor, size - cursor);
        count += 1U;
    }

    return count;
}

size_t mano_utf8_byte_at(const char *text, size_t size, size_t index) {
    size_t offset = 0U;

    while (index > 0U && offset < size) {
        offset = mano_utf8_next(text, size, offset);
        index -= 1U;
    }

    return offset;
}

size_t mano_utf8_codepoints_before(const char *text, size_t size, size_t byte) {
    size_t index = 0U;
    size_t offset = 0U;

    while (offset < byte && offset < size) {
        offset = mano_utf8_next(text, size, offset);
        index += 1U;
    }

    return index;
}

bool mano_utf8_ascii_space(char character) {
    return character == ' ' || character == '\t' || character == '\n' ||
           character == '\r' || character == '\v' || character == '\f';
}

void mano_utf8_trim_ascii(const char *text, size_t size, size_t *offset,
                          size_t *length) {
    size_t begin = 0U;
    size_t end = size;

    while (begin < end && mano_utf8_ascii_space(text[begin])) {
        begin += 1U;
    }

    while (end > begin && mano_utf8_ascii_space(text[end - 1U])) {
        end -= 1U;
    }

    *offset = begin;
    *length = end - begin;
}

mano_status_t mano_utf8_sanitize_display(const char *text, size_t size,
                                         char *out, size_t capacity,
                                         size_t *written) {
    if (out == NULL || written == NULL || (text == NULL && size != 0U)) {
        return MANO_ERR_INVALID;
    }

    size_t cursor = 0U;
    size_t offset = 0U;

    while (offset < size) {
        const mano_utf8_codepoint_t point =
            mano_utf8_decode(text, size, offset);

        const size_t step = point.length == 0U ? 1U : point.length;
        const uint32_t code = point.code;

        const bool replace = (code < 0x20U && code != '\t' && code != '\n') ||
                             code == 0x7FU || (code >= 0x80U && code <= 0x9FU);

        const bool drop = (code >= 0x200BU && code <= 0x200FU) ||
                          (code >= 0x202AU && code <= 0x202EU) ||
                          (code >= 0x2060U && code <= 0x2064U) ||
                          code == 0xFEFFU;

        if (replace) {
            if (cursor + 1U >= capacity) {
                return MANO_ERR_RANGE;
            }

            out[cursor++] = '?';
        } else if (!drop) {
            if (cursor + step >= capacity) {
                return MANO_ERR_RANGE;
            }

            memcpy(out + cursor, text + offset, step);
            cursor += step;
        }

        offset += step;
    }

    out[cursor] = '\0';
    *written = cursor;
    return MANO_OK;
}

char mano_utf8_ascii_lower(char character) {
    return (character >= 'A' && character <= 'Z')
               ? (char)(character - 'A' + 'a')
               : character;
}

size_t mano_utf8_encoded_size(uint32_t code) {
    if (code < 0x80U) {
        return 1U;
    }

    if (code < 0x800U) {
        return 2U;
    }

    if (code < 0x10000U) {
        return 3U;
    }

    return 4U;
}

size_t mano_utf8_encode(uint32_t code, char out[4]) {
    if ((code >= 0xD800U && code <= 0xDFFFU) || code > 0x10FFFFU) {
        code = 0xFFFDU;
    }

    if (code < 0x80U) {
        out[0] = (char)code;
        return 1U;
    }

    if (code < 0x800U) {
        out[0] = (char)(0xC0U | (code >> 6U));
        out[1] = (char)(0x80U | (code & 0x3FU));
        return 2U;
    }

    if (code < 0x10000U) {
        out[0] = (char)(0xE0U | (code >> 12U));
        out[1] = (char)(0x80U | ((code >> 6U) & 0x3FU));
        out[2] = (char)(0x80U | (code & 0x3FU));
        return 3U;
    }

    out[0] = (char)(0xF0U | (code >> 18U));
    out[1] = (char)(0x80U | ((code >> 12U) & 0x3FU));
    out[2] = (char)(0x80U | ((code >> 6U) & 0x3FU));
    out[3] = (char)(0x80U | (code & 0x3FU));
    return 4U;
}

mano_status_t mano_utf8_prefix(const char *text, size_t size, size_t count,
                               char *out, size_t capacity) {
    if (out == NULL || capacity == 0U || (text == NULL && size != 0U)) {
        return MANO_ERR_INVALID;
    }

    size_t written = 0U;
    size_t index = 0U;
    size_t cursor = 0U;

    while (index < count && cursor < size) {
        const size_t step = step_bytes(text + cursor, size - cursor);

        if (written + step >= capacity) {
            return MANO_ERR_RANGE;
        }

        written += step;
        cursor += step;
        index += 1U;
    }

    memcpy(out, text, written);
    out[written] = '\0';
    return MANO_OK;
}
