#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/inference/text/tokenizer_state.h"
#include "manotete/inference/text/vocab_state.h"
#include "manotete/inference/text/vocab_state_types.h"

mano_status_t mano_text_id_list_reserve(mano_text_id_list_t *list,
                                        size_t capacity) {
    if (list == NULL) {
        return MANO_ERR_INVALID;
    }

    if (capacity <= list->capacity) {
        return MANO_OK;
    }

    const size_t grown = list->capacity == 0U ? 16U : list->capacity * 2U;

    if (grown < list->capacity) {
        return MANO_ERR_ALLOC;
    }

    const size_t target = grown > capacity ? grown : capacity;

    if (target > SIZE_MAX / sizeof(uint32_t)) {
        return MANO_ERR_ALLOC;
    }

    uint32_t *items =
        (uint32_t *)realloc(list->items, target * sizeof(uint32_t));

    if (items == NULL) {
        return MANO_ERR_ALLOC;
    }

    list->items = items;
    list->capacity = target;
    return MANO_OK;
}

mano_status_t mano_text_id_list_push(mano_text_id_list_t *list, uint32_t id) {
    if (list == NULL) {
        return MANO_ERR_INVALID;
    }

    if (list->count == list->capacity) {
        const mano_status_t status =
            mano_text_id_list_reserve(list, list->count + 1U);

        if (status != MANO_OK) {
            return status;
        }
    }

    list->items[list->count++] = id;
    return MANO_OK;
}

mano_status_t mano_text_byte_list_push(mano_text_byte_list_t *list, char byte) {
    if (list == NULL) {
        return MANO_ERR_INVALID;
    }

    if (list->count == list->capacity) {
        const size_t capacity =
            list->capacity == 0U ? 64U : list->capacity * 2U;

        if (capacity < list->capacity) {
            return MANO_ERR_ALLOC;
        }

        char *items = (char *)realloc(list->items, capacity);

        if (items == NULL) {
            return MANO_ERR_ALLOC;
        }

        list->items = items;
        list->capacity = capacity;
    }

    list->items[list->count++] = byte;
    return MANO_OK;
}

mano_status_t mano_text_byte_list_terminate(mano_text_byte_list_t *list) {
    if (list == NULL) {
        return MANO_ERR_INVALID;
    }

    if (list->count == list->capacity) {
        const size_t capacity =
            list->capacity == 0U ? 64U : list->capacity * 2U;

        if (capacity < list->capacity) {
            return MANO_ERR_ALLOC;
        }

        char *items = (char *)realloc(list->items, capacity);

        if (items == NULL) {
            return MANO_ERR_ALLOC;
        }

        list->items = items;
        list->capacity = capacity;
    }

    list->items[list->count] = '\0';
    return MANO_OK;
}

static int hex_digit(char value) {
    if (value >= '0' && value <= '9') {
        return value - '0';
    }

    if (value >= 'a' && value <= 'f') {
        return value - 'a' + 10;
    }

    if (value >= 'A' && value <= 'F') {
        return value - 'A' + 10;
    }

    return -1;
}

static mano_status_t append_bytes(mano_text_byte_list_t *out, const char *bytes,
                                  size_t size) {
    for (size_t i = 0U; i < size; ++i) {
        const mano_status_t status = mano_text_byte_list_push(out, bytes[i]);

        if (status != MANO_OK) {
            return status;
        }
    }

    return MANO_OK;
}

static mano_status_t
append_unknown_byte_escape(const mano_text_token_data_t *token,
                           const char *utf8, size_t utf8_length,
                           mano_text_byte_list_t *out) {
    const char hex[] = "0123456789abcdef";
    const char prefix[] = "[UNK_BYTE_0x";
    mano_status_t status = append_bytes(out, prefix, sizeof prefix - 1U);

    for (size_t i = 0U; status == MANO_OK && i < utf8_length; ++i) {
        const uint8_t raw = (uint8_t)utf8[i];
        status = mano_text_byte_list_push(out, hex[raw >> 4U]);

        if (status == MANO_OK) {
            status = mano_text_byte_list_push(out, hex[raw & 0x0FU]);
        }
    }

    if (status == MANO_OK) {
        status = append_bytes(out, token->text, token->text_size);
    }

    if (status == MANO_OK) {
        status = mano_text_byte_list_push(out, ']');
    }

    return status;
}

static mano_status_t append_normal(const mano_text_token_data_t *token,
                                   mano_text_byte_list_t *out) {
    size_t pos = 0U;

    while (pos < token->text_size) {
        const size_t start = pos;
        uint32_t cpt = 0xFFFDU;

        if (mano_text_unicode_cpt_from_utf8(token->text, token->text_size, &pos,
                                            &cpt) != MANO_OK) {
            pos = start + 1U;
            cpt = 0xFFFDU;
        }

        uint8_t byte = 0U;

        if (mano_text_unicode_cpt_to_byte(cpt, &byte) == MANO_OK) {
            const mano_status_t status =
                mano_text_byte_list_push(out, (char)byte);

            if (status != MANO_OK) {
                return status;
            }

            continue;
        }

        char utf8[4];
        const size_t utf8_length = mano_text_unicode_cpt_to_utf8(cpt, utf8);

        const mano_status_t status =
            append_unknown_byte_escape(token, utf8, utf8_length, out);

        if (status != MANO_OK) {
            return status;
        }
    }

    return MANO_OK;
}

static mano_status_t append_byte(const mano_text_token_data_t *token,
                                 mano_text_byte_list_t *out) {
    if (token->text_size < 6U || token->text[0] != '<' ||
        token->text[1] != '0' || token->text[2] != 'x' ||
        token->text[5] != '>') {
        return MANO_OK;
    }

    uint32_t value = 0U;

    for (size_t i = 3U; i <= 4U; ++i) {
        const int digit = hex_digit(token->text[i]);

        if (digit < 0) {
            return mano_text_byte_list_push(out, (char)0xFFU);
        }

        value = (value * 16U) + (uint32_t)digit;
    }

    return mano_text_byte_list_push(out, (char)value);
}

mano_status_t
mano_text_vocab_state_append_piece(const mano_text_vocab_state_t *state,
                                   uint32_t id, bool special,
                                   mano_text_byte_list_t *out) {
    if (state == NULL || out == NULL || id >= state->vocab_size) {
        return MANO_ERR_INVALID;
    }

    const mano_text_token_data_t *token = &state->tokens[id];

    const uint32_t reserved =
        MANO_TEXT_TOKEN_ATTR_UNKNOWN | MANO_TEXT_TOKEN_ATTR_CONTROL;

    if (!special && (token->attr & reserved) != 0U) {
        return MANO_OK;
    }

    if ((token->attr & (reserved | MANO_TEXT_TOKEN_ATTR_USER_DEFINED)) != 0U) {
        return append_bytes(out, token->text, token->text_size);
    }

    if ((token->attr & MANO_TEXT_TOKEN_ATTR_NORMAL) != 0U) {
        return append_normal(token, out);
    }

    if ((token->attr & MANO_TEXT_TOKEN_ATTR_BYTE) != 0U) {
        return append_byte(token, out);
    }

    return MANO_OK;
}
