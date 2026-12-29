#include "manotete/game/data/model_common.h"

#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/core/utf8.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/data/text.h"
#include "manotete/game/text/builder.h"

#include "locales_embedded.h"

// The language names translation backends expect, index-aligned with the
// language enum; the original language has none.
static const char *const TTS_NAMES[11] = {
    NULL,      "Chinese",  "English", "German", "Italian", "Portuguese",
    "Spanish", "Japanese", "Korean",  "French", "Russian",
};

// The language codes stored beside the language enum; the original language
// carries the empty code.
static const char *const TTS_CODES[11] = {
    "", "zh", "en", "de", "it", "pt", "es", "ja", "ko", "fr", "ru",
};

static const size_t TTS_LANGUAGE_COUNT = 11U;

// The localized label key of every language, index-aligned with the enum.
static const char *const TTS_LABEL_KEYS[11] = {
    mano_i18n_embedded_key_langOriginal, mano_i18n_embedded_key_langChinese,
    mano_i18n_embedded_key_langEnglish,  mano_i18n_embedded_key_langGerman,
    mano_i18n_embedded_key_langItalian,  mano_i18n_embedded_key_langPortuguese,
    mano_i18n_embedded_key_langSpanish,  mano_i18n_embedded_key_langJapanese,
    mano_i18n_embedded_key_langKorean,   mano_i18n_embedded_key_langFrench,
    mano_i18n_embedded_key_langRussian,
};

const char *mano_tts_code(mano_tts_language_t language) {
    const size_t index = (size_t)language;

    if (index >= TTS_LANGUAGE_COUNT) {
        return TTS_CODES[0];
    }

    return TTS_CODES[index];
}

const char *mano_tts_name(mano_tts_language_t language) {
    const size_t index = (size_t)language;

    if (index >= TTS_LANGUAGE_COUNT) {
        return NULL;
    }

    return TTS_NAMES[index];
}

const char *mano_tts_label(mano_tts_language_t language) {
    const size_t index = (size_t)language;

    if (index >= TTS_LANGUAGE_COUNT) {
        return NULL;
    }

    const mano_locale_t *locale = mano_locale_instance();

    if (locale == NULL) {
        return NULL;
    }

    const char *key = TTS_LABEL_KEYS[index];

    return mano_locale_tr(locale, key, strlen(key));
}

// Rounds `scaled` to the nearest integer, ties to even, like `{:.Nf}` does.
static long long round_to_nearest_even(double scaled) {
    const double lower = floor(scaled);
    long long value = (long long)lower;
    const double fraction = scaled - lower;

    if (fraction > 0.5 || (fraction == 0.5 && value % 2 != 0)) {
        ++value;
    }

    return value;
}

static mano_text_result_t failed_text(mano_status_t status) {
    const mano_text_result_t result = {status, NULL};
    return result;
}

mano_text_result_t mano_fixed_text(mano_fixed_text_spec_t spec) {
    const size_t digits = spec.digits;
    long long scale = 1;

    if (digits > 18U) {
        return failed_text(MANO_ERR_RANGE);
    }

    for (size_t step = 0U; step < digits; ++step) {
        scale *= 10;
    }

    const long long scaled =
        round_to_nearest_even(fabs(spec.value) * (double)scale);

    mano_text_builder_t builder;

    mano_text_builder_init(&builder);
    mano_status_t status = MANO_OK;

    if (signbit(spec.value)) {
        status = mano_text_builder_push(&builder, '-');
    }

    if (status == MANO_OK) {
        char number[32];

        const int whole =
            snprintf(number, sizeof(number), "%lld", scaled / scale);

        if (whole <= 0 || (size_t)whole >= sizeof(number)) {
            status = MANO_ERR_RANGE;
        } else {
            status = mano_text_builder_append(&builder, number, (size_t)whole);
        }
    }

    if (status == MANO_OK && digits != 0U) {
        status = mano_text_builder_push(&builder, '.');
    }

    if (status == MANO_OK && digits != 0U) {
        const long long fraction = scaled % scale;
        char digits_text[32];

        const int fraction_length =
            snprintf(digits_text, sizeof(digits_text), "%lld", fraction);

        if (fraction_length <= 0 || (size_t)fraction_length > digits) {
            status = MANO_ERR_RANGE;
        } else {
            for (size_t pad = digits - (size_t)fraction_length;
                 pad > 0U && status == MANO_OK; --pad) {
                status = mano_text_builder_push(&builder, '0');
            }

            if (status == MANO_OK) {
                status = mano_text_builder_append(&builder, digits_text,
                                                  (size_t)fraction_length);
            }
        }
    }

    if (status != MANO_OK) {
        mano_text_builder_release(&builder);
        return failed_text(status);
    }

    return mano_text_builder_finish(&builder);
}

mano_text_result_t mano_floor_label(float y) {
    const float level = y / MANO_FLOOR_HEIGHT;
    const float surface = level >= 0.0F ? level + 1.0F : -level;
    const bool basement = level < 0.0F;
    const float rounded = roundf(surface);
    mano_text_builder_t builder;

    mano_text_builder_init(&builder);
    mano_status_t status = MANO_OK;

    if (basement) {
        status = mano_text_builder_push(&builder, 'B');
    }

    if (status == MANO_OK && fabsf(surface - rounded) < 0.05F) {
        char whole[32];
        const int length = snprintf(whole, sizeof(whole), "%dF", (int)rounded);

        if (length <= 0 || (size_t)length >= sizeof(whole)) {
            status = MANO_ERR_RANGE;
        } else {
            status = mano_text_builder_append(&builder, whole, (size_t)length);
        }
    } else if (status == MANO_OK) {
        const mano_fixed_text_spec_t spec = {(double)surface, 1U};
        const mano_text_result_t number = mano_fixed_text(spec);

        if (number.status != MANO_OK) {
            status = number.status;
        } else {
            status = mano_text_builder_append_cstr(&builder, number.text);
        }

        free(number.text);

        if (status == MANO_OK) {
            status = mano_text_builder_push(&builder, 'F');
        }
    }

    if (status != MANO_OK) {
        mano_text_builder_release(&builder);
        return failed_text(status);
    }

    return mano_text_builder_finish(&builder);
}

mano_text_result_t mano_name_trim(const char *name, size_t size) {
    if (name == NULL && size != 0U) {
        return failed_text(MANO_ERR_INVALID);
    }

    size_t offset = 0U;
    size_t length = 0U;

    mano_utf8_trim_ascii(name, size, &offset, &length);

    mano_text_builder_t builder;

    mano_text_builder_init(&builder);

    const mano_status_t status =
        mano_text_builder_append(&builder, name + offset, length);

    if (status != MANO_OK) {
        mano_text_builder_release(&builder);
        return failed_text(status);
    }

    return mano_text_builder_finish(&builder);
}

mano_text_result_t mano_name_folded(const char *name, size_t size) {
    if (name == NULL && size != 0U) {
        return failed_text(MANO_ERR_INVALID);
    }

    size_t offset = 0U;
    size_t length = 0U;

    mano_utf8_trim_ascii(name, size, &offset, &length);

    mano_text_builder_t builder;

    mano_text_builder_init(&builder);

    mano_status_t status = MANO_OK;

    for (size_t index = 0U; index < length && status == MANO_OK; ++index) {
        status = mano_text_builder_push(
            &builder, mano_utf8_ascii_lower(name[offset + index]));
    }

    if (status != MANO_OK) {
        mano_text_builder_release(&builder);
        return failed_text(status);
    }

    return mano_text_builder_finish(&builder);
}

mano_status_t mano_id_pair_clone(const mano_id_pair_t *source,
                                 mano_id_pair_t *out) {
    if (source == NULL || out == NULL) {
        return MANO_ERR_INVALID;
    }

    mano_id_pair_t copy = {NULL, NULL};
    mano_status_t status = mano_text_clone(source->from, &copy.from);

    if (status == MANO_OK) {
        status = mano_text_clone(source->to, &copy.to);
    }

    if (status != MANO_OK) {
        mano_text_release(&copy.from);
        return status;
    }

    *out = copy;
    return MANO_OK;
}

void mano_id_pair_destroy(mano_id_pair_t *pair) {
    if (pair == NULL) {
        return;
    }

    mano_text_release(&pair->from);
    mano_text_release(&pair->to);
}
