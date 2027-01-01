#include <stddef.h>
#include <stdint.h>

#include "manotete/inference/status.h"
#include "manotete/inference/text/tokenizer_state.h"

mano_status_t mano_text_unicode_cpt_from_utf8(const char *text,
                                              size_t text_size, size_t *offset,
                                              uint32_t *out) {
    if (text == NULL || offset == NULL || out == NULL) {
        return MANO_ERR_INVALID;
    }

    const size_t start = *offset;

    if (start >= text_size) {
        *out = 0xFFFDU;
        return MANO_ERR_PARSE;
    }

    const uint8_t first = (uint8_t)text[start];
    uint32_t value = 0U;
    size_t used = 1U;

    if (first < 0x80U) {
        value = first;
    } else if ((first & 0xE0U) == 0xC0U) {
        value = (uint32_t)(first & 0x1FU);
        used = 2U;
    } else if ((first & 0xF0U) == 0xE0U) {
        value = (uint32_t)(first & 0x0FU);
        used = 3U;
    } else if ((first & 0xF8U) == 0xF0U) {
        value = (uint32_t)(first & 0x07U);
        used = 4U;
    } else {
        *out = 0xFFFDU;
        return MANO_ERR_PARSE;
    }

    for (size_t i = 1U; i < used; ++i) {
        if (start + i >= text_size ||
            ((uint8_t)text[start + i] & 0xC0U) != 0x80U) {
            *out = 0xFFFDU;
            return MANO_ERR_PARSE;
        }

        value = (value << 6U) | (uint32_t)((uint8_t)text[start + i] & 0x3FU);
    }

    if (used == 2U && value < 0x80U) {
        *out = 0xFFFDU;
        return MANO_ERR_PARSE;
    }

    if (used == 3U && value < 0x800U) {
        *out = 0xFFFDU;
        return MANO_ERR_PARSE;
    }

    if (used == 4U && (value < 0x10000U || value > 0x10FFFFU)) {
        *out = 0xFFFDU;
        return MANO_ERR_PARSE;
    }

    *out = value;
    *offset = start + used;
    return MANO_OK;
}

size_t mano_text_unicode_cpt_to_utf8(uint32_t cpt, char *out) {
    if (cpt < 0x80U) {
        out[0] = (char)cpt;
        return 1U;
    }

    if (cpt < 0x800U) {
        out[0] = (char)(0xC0U | (cpt >> 6U));
        out[1] = (char)(0x80U | (cpt & 0x3FU));
        return 2U;
    }

    if (cpt < 0x10000U) {
        out[0] = (char)(0xE0U | (cpt >> 12U));
        out[1] = (char)(0x80U | ((cpt >> 6U) & 0x3FU));
        out[2] = (char)(0x80U | (cpt & 0x3FU));
        return 3U;
    }

    out[0] = (char)(0xF0U | (cpt >> 18U));
    out[1] = (char)(0x80U | ((cpt >> 12U) & 0x3FU));
    out[2] = (char)(0x80U | ((cpt >> 6U) & 0x3FU));
    out[3] = (char)(0x80U | (cpt & 0x3FU));
    return 4U;
}

mano_status_t mano_text_unicode_cpt_to_byte(uint32_t cpt, uint8_t *out) {
    if ((cpt >= 0x21U && cpt <= 0x7EU) || (cpt >= 0xA1U && cpt <= 0xACU) ||
        (cpt >= 0xAEU && cpt <= 0xFFU)) {
        *out = (uint8_t)cpt;
        return MANO_OK;
    }

    if (cpt >= 0x100U && cpt <= 0x120U) {
        *out = (uint8_t)(cpt - 0x100U);
        return MANO_OK;
    }

    if (cpt == 0x121U) {
        *out = 0x7FU;
        return MANO_OK;
    }

    if (cpt >= 0x122U && cpt <= 0x142U) {
        *out = (uint8_t)(0x80U + (cpt - 0x122U));
        return MANO_OK;
    }

    if (cpt == 0x143U) {
        *out = 0xADU;
        return MANO_OK;
    }

    return MANO_ERR_RANGE;
}

uint32_t mano_text_unicode_byte_to_cpt(uint8_t byte) {
    if ((byte >= 0x21U && byte <= 0x7EU) || (byte >= 0xA1U && byte <= 0xACU) ||
        (byte >= 0xAEU && byte <= 0xFFU)) {
        return byte;
    }

    if (byte <= 0x20U) {
        return 0x100U + byte;
    }

    if (byte == 0x7FU) {
        return 0x121U;
    }

    if (byte <= 0xA0U) {
        return 0x122U + (byte - 0x80U);
    }

    return 0x143U;
}
