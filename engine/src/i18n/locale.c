#include "manotete/engine/i18n/locale.h"

#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <threads.h>

#include <SDL3/SDL.h>

#include "manotete/engine/core/format.h"
#include "manotete/engine/core/log_state.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/utf8.h"
#include "manotete/engine/platform/raw_zlib.h"

#include "locales_embedded.h"

// One localized text, borrowed from the inflated arena; the byte after the
// last one is the NUL that terminates it there.
typedef struct locale_text {
    const char *text;
    size_t size;
} locale_text;

// A slot of the open-addressed key table: `key == NULL` marks a free slot.
typedef struct locale_key_slot {
    const char *key;
    size_t size;
    size_t index;
} locale_key_slot;

// One pass over a `{KEY}` template: it only accumulates the byte count when
// `out` is NULL, so the caller allocates the exact result once and walks the
// template a second time to fill it.
typedef struct locale_expansion {
    char *out;
    size_t written;
} locale_expansion;

struct mano_locale {
    uint8_t *arena;
    size_t arena_size;
    locale_text *texts;
    size_t built_languages;
    locale_key_slot *slots;
    size_t slot_count;
    mano_language_option_t *options;
    size_t option_count;
    bool options_ready;
    atomic_size_t active_language;
};

static size_t language_total(void) { return mano_i18n_embedded_language_count; }

static size_t key_total(void) { return mano_i18n_embedded_key_count; }

static const mano_i18n_embedded_language_entry_t *language_entry(size_t index) {
    return &mano_i18n_embedded_languages[index];
}

static size_t embedded_key_size(size_t index) {
    return strlen(mano_i18n_embedded_keys[index]);
}

// The caller owns the returned text; a failed allocation reports ERR_ALLOC.
static mano_text_result_t duplicate_result(const char *text, size_t size) {
    char *copy = malloc(size + 1U);

    if (copy == NULL) {
        return (mano_text_result_t){MANO_ERR_ALLOC, NULL};
    }

    if (size > 0U) {
        memcpy(copy, text, size);
    }

    copy[size] = '\0';
    return (mano_text_result_t){MANO_OK, copy};
}

static bool same_ignore_case(const char *left, size_t left_size,
                             const char *right, size_t right_size) {
    if (left_size != right_size) {
        return false;
    }

    for (size_t index = 0U; index < left_size; ++index) {
        if (mano_utf8_ascii_lower(left[index]) !=
            mano_utf8_ascii_lower(right[index])) {
            return false;
        }
    }

    return true;
}

static size_t primary_subtag_length(const char *code, size_t size) {
    for (size_t index = 0U; index < size; ++index) {
        if (code[index] == '_' || code[index] == '-') {
            return index;
        }
    }

    return size;
}

// Matches a whole code first and its primary subtag second, so `zh-CN` and
// `zh_TW` both reach `zh`.
static size_t locate_language(const char *code, size_t size) {
    const size_t total = language_total();
    const size_t primary_size = primary_subtag_length(code, size);

    for (size_t pass = 0U; pass < 2U; ++pass) {
        for (size_t index = 0U; index < total; ++index) {
            const char *candidate = language_entry(index)->code;
            const size_t candidate_size = strlen(candidate);

            const size_t compared =
                pass == 0U ? candidate_size
                           : primary_subtag_length(candidate, candidate_size);

            const size_t wanted = pass == 0U ? size : primary_size;

            if (same_ignore_case(candidate, compared, code, wanted)) {
                return index;
            }
        }
    }

    return total;
}

// The build names the default language, so the starting index is resolved from
// its code instead of assuming the embedded order keeps it first.
static size_t default_language_index(void) {
    const char *code = mano_i18n_embedded_default_language;
    const size_t index = locate_language(code, strlen(code));
    return index == language_total() ? 0U : index;
}

static size_t active_language_index(const mano_locale_t *locale) {
    const size_t index = atomic_load(&locale->active_language);
    return index < language_total() ? index : default_language_index();
}

static uint64_t hash_key(const char *key, size_t size) {
    uint64_t hash = UINT64_C(14695981039346656037);

    for (size_t index = 0U; index < size; ++index) {
        hash ^= (uint64_t)(unsigned char)key[index];
        hash *= UINT64_C(1099511628211);
    }

    return hash;
}

static void insert_key_slot(mano_locale_t *locale, const char *key, size_t size,
                            size_t index) {
    const size_t mask = locale->slot_count - 1U;
    size_t at = (size_t)(hash_key(key, size) & (uint64_t)mask);

    while (locale->slots[at].key != NULL) {
        if (locale->slots[at].size == size &&
            memcmp(locale->slots[at].key, key, size) == 0) {
            locale->slots[at].index = index;
            return;
        }

        at = (at + 1U) & mask;
    }

    locale->slots[at].key = key;
    locale->slots[at].size = size;
    locale->slots[at].index = index;
}

static mano_status_t build_key_slots(mano_locale_t *locale) {
    const size_t keys = key_total();

    if (keys == 0U) {
        return MANO_OK;
    }

    size_t capacity = 1U;

    while (capacity < keys * 2U) {
        if (capacity > (SIZE_MAX / 2U)) {
            return MANO_ERR_ALLOC;
        }

        capacity *= 2U;
    }

    locale_key_slot *slots = calloc(capacity, sizeof(*slots));

    if (slots == NULL) {
        return MANO_ERR_ALLOC;
    }

    locale->slots = slots;
    locale->slot_count = capacity;

    for (size_t index = 0U; index < keys; ++index) {
        const char *key = mano_i18n_embedded_keys[index];
        insert_key_slot(locale, key, embedded_key_size(index), index);
    }

    return MANO_OK;
}

// The table is sized at twice the key count, so an insertion always leaves a
// free slot and a probe can never wrap around to a full table.
static size_t locate_key(const mano_locale_t *locale, const char *key,
                         size_t size) {
    if (locale == NULL || locale->slots == NULL || locale->slot_count == 0U ||
        key == NULL) {
        return key_total();
    }

    const size_t mask = locale->slot_count - 1U;
    size_t at = (size_t)(hash_key(key, size) & (uint64_t)mask);

    while (locale->slots[at].key != NULL) {
        const locale_key_slot *slot = &locale->slots[at];

        if (slot->size == size && memcmp(slot->key, key, size) == 0) {
            return slot->index;
        }

        at = (at + 1U) & mask;
    }

    return key_total();
}

static bool text_of(const mano_locale_t *locale, size_t language, size_t index,
                    locale_text *out) {
    if (locale == NULL || locale->texts == NULL || index >= key_total() ||
        language >= locale->built_languages) {
        return false;
    }

    *out = locale->texts[(language * key_total()) + index];
    return true;
}

static bool current_text(const mano_locale_t *locale, size_t index,
                         locale_text *out) {
    return text_of(locale, active_language_index(locale), index, out);
}

// Reads every language block out of the arena in embedded key order. One
// language holding the wrong number of texts abandons the whole table rather
// than building a partial one: a truncated block would shift every later text
// of that language onto the wrong key.
static mano_status_t build_texts(mano_locale_t *locale) {
    const size_t languages = language_total();
    const size_t keys = key_total();

    if (locale->arena == NULL || languages == 0U || keys == 0U) {
        return MANO_OK;
    }

    if (languages > (SIZE_MAX / keys) ||
        languages * keys > (SIZE_MAX / sizeof(locale_text))) {
        return MANO_ERR_ALLOC;
    }

    locale_text *texts = calloc(languages * keys, sizeof(*texts));

    if (texts == NULL) {
        return MANO_ERR_ALLOC;
    }

    for (size_t language = 0U; language < languages; ++language) {
        size_t cursor = (size_t)language_entry(language)->texts_offset;

        if (cursor > locale->arena_size) {
            free(texts);
            return MANO_OK;
        }

        for (size_t index = 0U; index < keys; ++index) {
            size_t stop = cursor;

            while (stop < locale->arena_size && locale->arena[stop] != 0U) {
                ++stop;
            }

            if (stop >= locale->arena_size) {
                free(texts);
                return MANO_OK;
            }

            texts[(language * keys) + index].text =
                (const char *)(locale->arena + cursor);

            texts[(language * keys) + index].size = stop - cursor;
            cursor = stop + 1U;
        }
    }

    locale->texts = texts;
    locale->built_languages = languages;
    return MANO_OK;
}

// The blob inflates once into the arena every text then borrows from; a blob
// that does not inflate leaves the tables empty so every lookup answers with no
// text, as a damaged archive must. Only a failed allocation outranks that
// tolerance.
static mano_status_t inflate_and_build(mano_locale_t *locale) {
    const mano_bytes_result_t inflated = mano_raw_zlib_inflate(
        mano_i18n_embedded_blob, (size_t)mano_i18n_embedded_blob_size,
        (size_t)mano_i18n_embedded_blob_raw_size);

    if (inflated.status != MANO_OK) {
        return inflated.status == MANO_ERR_ALLOC ? inflated.status : MANO_OK;
    }

    locale->arena = inflated.data;
    locale->arena_size = inflated.size;
    return build_texts(locale);
}

// The option names are localized, so the list is rebuilt after every language
// change; the option array itself never moves.
static void refresh_options(mano_locale_t *locale) {
    locale->options_ready = false;

    for (size_t index = 0U; index < locale->option_count; ++index) {
        const mano_i18n_embedded_language_entry_t *entry =
            language_entry(index);

        const char *name_key = entry->name_key;
        const char *name = mano_locale_tr(locale, name_key, strlen(name_key));

        locale->options[index].code = entry->code;
        locale->options[index].name = name != NULL ? name : name_key;
    }

    locale->options_ready = true;
}

mano_locale_t *mano_locale_create(void) {
    mano_locale_t *locale = calloc(1U, sizeof(*locale));

    if (locale == NULL) {
        return NULL;
    }

    atomic_init(&locale->active_language, default_language_index());

    if (inflate_and_build(locale) != MANO_OK ||
        build_key_slots(locale) != MANO_OK) {
        mano_locale_destroy(locale);
        return NULL;
    }

    locale->option_count = language_total();

    if (locale->option_count != 0U) {
        locale->options =
            calloc(locale->option_count, sizeof(*locale->options));

        if (locale->options == NULL) {
            mano_locale_destroy(locale);
            return NULL;
        }
    }

    refresh_options(locale);
    return locale;
}

void mano_locale_destroy(mano_locale_t *locale) {
    if (locale == NULL) {
        return;
    }

    free(locale->texts);
    free(locale->arena);
    free(locale->slots);
    free(locale->options);
    free(locale);
}

typedef struct locale_instance_gate {
    once_flag once;
    mtx_t mutex;
    bool ready;
    mano_locale_t *value;
} locale_instance_gate_t;

static locale_instance_gate_t *locale_instance_gate(void) {
    static locale_instance_gate_t gate = {.once = ONCE_FLAG_INIT};
    return &gate;
}

static void init_locale_gate(void) {
    locale_instance_gate_t *gate = locale_instance_gate();
    gate->ready = mtx_init(&gate->mutex, mtx_plain) == thrd_success;
}

mano_locale_t *mano_locale_instance(void) {
    locale_instance_gate_t *gate = locale_instance_gate();
    call_once(&gate->once, init_locale_gate);

    if (!gate->ready) {
        return NULL;
    }

    (void)mtx_lock(&gate->mutex);

    if (gate->value == NULL) {
        gate->value = mano_locale_create();

        if (gate->value != NULL) {
            // Registering here keeps the log sink's direction independent of
            // i18n: core never reaches i18n, and the sink only calls through
            // the callback it is given.
            mano_log_state_set_localizer(mano_log_state_instance(),
                                         mano_locale_log_translate,
                                         gate->value);
        }
    }

    (void)mtx_unlock(&gate->mutex);
    return gate->value;
}

const char *mano_locale_instance_tr(const char *key) {
    if (key == NULL) {
        return NULL;
    }

    const mano_locale_t *locale = mano_locale_instance();

    return locale != NULL ? mano_locale_tr(locale, key, strlen(key)) : NULL;
}

// Resolves one preferred locale to an embedded language index; `language_total`
// means no embedded language matches. The region-qualified code is tried first
// so `zh_TW` can pick a regional entry before the plain `zh` fallback.
static size_t locate_preferred(const SDL_Locale *entry) {
    const size_t total = language_total();

    if (entry == NULL || entry->language == NULL) {
        return total;
    }

    const size_t language_size = strlen(entry->language);

    if (entry->country != NULL) {
        const size_t country_size = strlen(entry->country);
        const size_t combined_size = language_size + 1U + country_size;
        char *combined = malloc(combined_size + 1U);

        if (combined != NULL) {
            memcpy(combined, entry->language, language_size);
            combined[language_size] = '_';

            memcpy(combined + language_size + 1U, entry->country,
                   country_size + 1U);

            const size_t found = locate_language(combined, combined_size);

            free(combined);

            if (found != total) {
                return found;
            }
        }
    }

    return locate_language(entry->language, language_size);
}

mano_text_result_t mano_locale_detect(const mano_locale_t *locale) {
    (void)locale;

    const char *found = mano_i18n_embedded_default_language;

    int count = 0;
    SDL_Locale **entries = SDL_GetPreferredLocales(&count);
    int at = 0;

    while (entries != NULL && at < count) {
        const size_t index = locate_preferred(entries[at]);

        if (index != language_total()) {
            found = language_entry(index)->code;
            break;
        }

        ++at;
    }

    SDL_free((void *)entries);
    return duplicate_result(found, strlen(found));
}

mano_status_t mano_locale_set_language(mano_locale_t *locale, const char *code,
                                       size_t code_size) {
    if (locale == NULL || code == NULL || code_size == 0U) {
        return MANO_ERR_INVALID;
    }

    const size_t index = locate_language(code, code_size);

    atomic_store(&locale->active_language,
                 index == language_total() ? default_language_index() : index);

    refresh_options(locale);
    return MANO_OK;
}

const char *mano_locale_language(const mano_locale_t *locale) {
    if (locale == NULL) {
        return NULL;
    }

    return language_entry(active_language_index(locale))->code;
}

const char *mano_locale_tr(const mano_locale_t *locale, const char *key,
                           size_t key_size) {
    if (locale == NULL || key == NULL) {
        return NULL;
    }

    const size_t index = locate_key(locale, key, key_size);

    if (index == key_total()) {
        return NULL;
    }

    locale_text text;

    return current_text(locale, index, &text) ? text.text : NULL;
}

// Counts when `expansion->out` is NULL and copies otherwise; the two passes
// see the same immutable tables, so the measured length is exact. `locale` may
// be NULL, in which case placeholders stay verbatim.
static bool expansion_append(locale_expansion *expansion, const char *data,
                             size_t size) {
    if (size > SIZE_MAX - expansion->written) {
        return false;
    }

    if (expansion->out != NULL && size > 0U) {
        memcpy(expansion->out + expansion->written, data, size);
    }

    expansion->written += size;
    return true;
}

static bool expand_placeholders(const mano_locale_t *locale, const char *text,
                                size_t size, locale_expansion *expansion) {
    size_t position = 0U;

    while (position < size) {
        size_t open = position;

        while (open < size && text[open] != '{') {
            ++open;
        }

        if (!expansion_append(expansion, text + position, open - position)) {
            return false;
        }

        if (open == size) {
            return true;
        }

        size_t close = open + 1U;

        while (close < size && text[close] != '}') {
            ++close;
        }

        // An unterminated `{` keeps the rest of the text verbatim.
        if (close == size) {
            return expansion_append(expansion, text + open, size - open);
        }

        const size_t name_start = open + 1U;

        const size_t index =
            locate_key(locale, text + name_start, close - name_start);

        locale_text found;

        const bool replaced =
            index != key_total() && current_text(locale, index, &found);

        // A placeholder naming no entry, or one whose table failed to build,
        // stays verbatim.
        const char *piece = replaced ? found.text : text + open;
        const size_t piece_size = replaced ? found.size : close - open + 1U;

        if (!expansion_append(expansion, piece, piece_size)) {
            return false;
        }

        position = close + 1U;
    }

    return true;
}

mano_text_result_t mano_locale_localize(const mano_locale_t *locale,
                                        const char *text, size_t size) {
    if (text == NULL && size != 0U) {
        return (mano_text_result_t){MANO_ERR_INVALID, NULL};
    }

    locale_expansion measured = {NULL, 0U};

    if (!expand_placeholders(locale, text, size, &measured)) {
        return (mano_text_result_t){MANO_ERR_ALLOC, NULL};
    }

    char *result = malloc(measured.written + 1U);

    if (result == NULL) {
        return (mano_text_result_t){MANO_ERR_ALLOC, NULL};
    }

    locale_expansion filled = {result, 0U};

    if (!expand_placeholders(locale, text, size, &filled)) {
        free(result);
        return (mano_text_result_t){MANO_ERR_ALLOC, NULL};
    }

    result[filled.written] = '\0';
    return (mano_text_result_t){MANO_OK, result};
}

size_t mano_locale_language_count(const mano_locale_t *locale) {
    if (locale == NULL || !locale->options_ready) {
        return 0U;
    }

    return locale->option_count;
}

const mano_language_option_t *
mano_locale_language_at(const mano_locale_t *locale, size_t index) {
    if (locale == NULL || !locale->options_ready ||
        index >= locale->option_count) {
        return NULL;
    }

    return &locale->options[index];
}

static int compare_codepoints(const void *first_entry,
                              const void *second_entry) {
    const uint32_t first = *(const uint32_t *)first_entry;
    const uint32_t second = *(const uint32_t *)second_entry;

    if (first < second) {
        return -1;
    }

    return first > second ? 1 : 0;
}

// Writes one entry per code point, so the buffer is sized exactly by a prior
// `utf8_count`; malformed bytes decode to U+FFFD and still advance.
static void fill_codepoints(const char *text, size_t size, uint32_t *points,
                            size_t *written) {
    size_t offset = 0U;

    while (offset < size) {
        const mano_utf8_codepoint_t decoded =
            mano_utf8_decode(text, size, offset);

        points[*written] = decoded.code;
        ++*written;
        offset += decoded.length == 0U ? 1U : decoded.length;
    }
}

// Mirrors `sort` + `unique`: one ascending run per code point. `points` becomes
// owned by the result, and a zero count keeps the NULL pointer.
static mano_codepoints_result_t codepoints_finish(uint32_t *points,
                                                  size_t count) {
    if (count > 1U) {
        qsort(points, count, sizeof(*points), compare_codepoints);

        size_t unique = 1U;

        for (size_t index = 1U; index < count; ++index) {
            if (points[index] != points[unique - 1U]) {
                points[unique] = points[index];
                ++unique;
            }
        }

        count = unique;
    }

    return (mano_codepoints_result_t){MANO_OK, points, count};
}

// Zero code points needs no ownership, so the empty case leaves `*out` NULL and
// still lets the result carry no pointer.
static mano_status_t alloc_codepoints(size_t total, uint32_t **out) {
    *out = NULL;

    if (total == 0U) {
        return MANO_OK;
    }

    if (total > (SIZE_MAX / sizeof(**out))) {
        return MANO_ERR_ALLOC;
    }

    *out = malloc(total * sizeof(**out));
    return *out == NULL ? MANO_ERR_ALLOC : MANO_OK;
}

// `build_texts` installs the whole table or none, so every one of the
// `built_languages * key_total()` slots can be read once built.
mano_codepoints_result_t mano_locale_codepoints(const mano_locale_t *locale) {
    if (locale == NULL) {
        return (mano_codepoints_result_t){MANO_ERR_INVALID, NULL, 0U};
    }

    const size_t entries = locale->built_languages * key_total();
    size_t total = 0U;

    // One code point never spans less than one byte, so the sum cannot exceed
    // the arena the texts borrow from.
    for (size_t at = 0U; at < entries; ++at) {
        const locale_text *text = &locale->texts[at];
        total += mano_utf8_count(text->text, text->size);
    }

    uint32_t *points = NULL;
    const mano_status_t status = alloc_codepoints(total, &points);

    if (status != MANO_OK) {
        return (mano_codepoints_result_t){status, NULL, 0U};
    }

    size_t written = 0U;

    for (size_t at = 0U; at < entries; ++at) {
        const locale_text *text = &locale->texts[at];
        fill_codepoints(text->text, text->size, points, &written);
    }

    return codepoints_finish(points, written);
}

mano_codepoints_result_t mano_locale_codepoints_of(const char *text,
                                                   size_t size) {
    if (text == NULL && size != 0U) {
        return (mano_codepoints_result_t){MANO_ERR_INVALID, NULL, 0U};
    }

    uint32_t *points = NULL;

    const mano_status_t status =
        alloc_codepoints(mano_utf8_count(text, size), &points);

    if (status != MANO_OK) {
        return (mano_codepoints_result_t){status, NULL, 0U};
    }

    size_t written = 0U;

    fill_codepoints(text, size, points, &written);
    return codepoints_finish(points, written);
}

mano_text_result_t mano_locale_format_va(const mano_locale_t *locale,
                                         const char *template_key,
                                         va_list args) {
    const char *text = NULL;

    if (template_key != NULL) {
        text = mano_locale_tr(locale, template_key, strlen(template_key));
    }

    if (text == NULL) {
        text = template_key == NULL ? "" : template_key;
    }

    va_list copy;
    va_copy(copy, args);
    const mano_text_result_t rendered = mano_format_render_va(text, copy);
    va_end(copy);

    if (rendered.status == MANO_OK || rendered.status == MANO_ERR_ALLOC) {
        return rendered;
    }

    // A template that does not parse degrades to its own text, the original's
    // catch-all tolerance; only an allocation failure is reported.
    return duplicate_result(text, strlen(text));
}

mano_text_result_t mano_locale_format(const mano_locale_t *locale,
                                      const char *template_key, ...) {
    va_list args;
    va_start(args, template_key);

    const mano_text_result_t result =
        mano_locale_format_va(locale, template_key, args);

    va_end(args);
    return result;
}

const char *mano_locale_log_translate(const char *key, size_t key_size,
                                      void *context) {
    if (context == NULL) {
        return NULL;
    }

    return mano_locale_tr(context, key, key_size);
}
