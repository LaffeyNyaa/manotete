#include "manotete/game/data/naming.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/core/utf8.h"
#include "manotete/engine/platform/archive.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/game/data/model_common.h"
#include "manotete/game/data/text.h"
#include "manotete/game/text/builder.h"
#include "manotete/game/text/utf8.h"

static const char FORBIDDEN_CHARS[] = "/\\:*?\"<>|";

static const char *const DEVICE_NAMES[22] = {
    "con",  "prn",  "aux",  "nul",  "com1", "com2", "com3", "com4",
    "com5", "com6", "com7", "com8", "com9", "lpt1", "lpt2", "lpt3",
    "lpt4", "lpt5", "lpt6", "lpt7", "lpt8", "lpt9",
};

static const size_t DEVICE_NAME_COUNT = 22U;

static bool is_forbidden(char value) {
    return strchr(FORBIDDEN_CHARS, value) != NULL;
}

static bool reserved_device(const char *name, size_t size) {
    size_t base_length = 0U;

    while (base_length < size && name[base_length] != '.') {
        ++base_length;
    }

    if (base_length > 8U) {
        return false;
    }

    char lowered[9];
    size_t index = 0U;

    for (; index < base_length; ++index) {
        lowered[index] = mano_utf8_ascii_lower(name[index]);
    }

    lowered[index] = '\0';

    for (size_t device = 0U; device < DEVICE_NAME_COUNT; ++device) {
        if (strcmp(lowered, DEVICE_NAMES[device]) == 0) {
            return true;
        }
    }

    return false;
}

static char repair_char(char value) {
    const unsigned char byte = (unsigned char)value;

    if (byte < 0x20U || byte == 0x7FU) {
        return '_';
    }

    return is_forbidden(value) ? '_' : value;
}

static mano_text_result_t failed_text(mano_status_t status) {
    const mano_text_result_t result = {status, NULL};
    return result;
}

// Drops trailing dots and spaces, which every filesystem rejects.
static void trim_tail(mano_text_builder_t *builder) {
    while (builder->size != 0U) {
        const char tail = builder->data[builder->size - 1U];

        if (tail != '.' && tail != ' ') {
            break;
        }

        mano_text_builder_pop(builder);
    }
}

bool mano_name_usable(const char *name, size_t size) {
    if (name == NULL || size == 0U || size >= MANO_NAME_CAPACITY) {
        return false;
    }

    if ((size == 1U && name[0] == '.') ||
        (size == 2U && name[0] == '.' && name[1] == '.')) {
        return false;
    }

    const char last = name[size - 1U];

    if (last == '.' || last == ' ') {
        return false;
    }

    for (size_t index = 0U; index < size; ++index) {
        const unsigned char byte = (unsigned char)name[index];

        if (byte < 0x20U || byte == 0x7FU || is_forbidden(name[index])) {
            return false;
        }
    }

    return !reserved_device(name, size);
}

bool mano_id_usable(const char *id, size_t size) {
    if (!mano_archive_safe_relative(id, size)) {
        return false;
    }

    for (size_t index = 0U; index < size; ++index) {
        if (id[index] == '/' || id[index] == '\\') {
            return false;
        }
    }

    return true;
}

mano_text_result_t mano_name_repair(const char *raw, size_t raw_size,
                                    const char *fallback,
                                    size_t fallback_size) {
    if ((raw == NULL && raw_size != 0U) ||
        (fallback == NULL && fallback_size != 0U)) {
        return failed_text(MANO_ERR_INVALID);
    }

    size_t offset = 0U;
    size_t length = 0U;

    mano_utf8_trim_ascii(raw, raw_size, &offset, &length);

    mano_text_builder_t builder;

    mano_text_builder_init(&builder);
    mano_status_t status = MANO_OK;

    for (size_t index = 0U; index < length && status == MANO_OK; ++index) {
        status =
            mano_text_builder_push(&builder, repair_char(raw[offset + index]));
    }

    if (status == MANO_OK) {
        trim_tail(&builder);
    }

    // A reserved device name gets one `_` inserted before its first dot, or
    // appended when it carries no dot.
    if (status == MANO_OK && reserved_device(builder.data, builder.size)) {
        size_t dot = 0U;

        while (dot < builder.size && builder.data[dot] != '.') {
            ++dot;
        }

        if (dot == builder.size) {
            status = mano_text_builder_push(&builder, '_');
        } else {
            mano_text_builder_t rebuilt;

            mano_text_builder_init(&rebuilt);
            status = mano_text_builder_append(&rebuilt, builder.data, dot);

            if (status == MANO_OK) {
                status = mano_text_builder_push(&rebuilt, '_');
            }

            if (status == MANO_OK) {
                status = mano_text_builder_append(&rebuilt, builder.data + dot,
                                                  builder.size - dot);
            }

            if (status == MANO_OK) {
                mano_text_builder_release(&builder);
                builder = rebuilt;
                mano_text_builder_init(&rebuilt);
            }

            mano_text_builder_release(&rebuilt);
        }
    }

    if (status == MANO_OK) {
        const size_t budget = MANO_NAME_CAPACITY - 1U;

        const size_t fit =
            mano_text_utf8_prefix_length(builder.data, builder.size, budget);

        while (builder.size > fit) {
            mano_text_builder_pop(&builder);
        }

        trim_tail(&builder);
    }

    if (status == MANO_OK && builder.size == 0U) {
        size_t fallback_offset = 0U;
        size_t fallback_length = 0U;

        mano_utf8_trim_ascii(fallback, fallback_size, &fallback_offset,
                             &fallback_length);

        status = mano_text_builder_append(&builder, fallback + fallback_offset,
                                          fallback_length);
    }

    if (status != MANO_OK) {
        mano_text_builder_release(&builder);
        return failed_text(status);
    }

    return mano_text_builder_finish(&builder);
}

mano_text_result_t mano_name_fit(const char *base, size_t base_size,
                                 size_t extra) {
    if (base == NULL && base_size != 0U) {
        return failed_text(MANO_ERR_INVALID);
    }

    mano_text_builder_t builder;

    mano_text_builder_init(&builder);

    if (extra < MANO_NAME_CAPACITY) {
        const size_t budget = MANO_NAME_CAPACITY - 1U - extra;

        const size_t fit =
            mano_text_utf8_prefix_length(base, base_size, budget);

        const mano_status_t status =
            mano_text_builder_append(&builder, base, fit);

        if (status != MANO_OK) {
            mano_text_builder_release(&builder);
            return failed_text(status);
        }
    }

    return mano_text_builder_finish(&builder);
}

mano_text_result_t mano_rewrite_path_prefix(const char *value,
                                            size_t value_size,
                                            mano_path_prefix_pair_t prefixes) {
    if ((value == NULL && value_size != 0U) ||
        (prefixes.from == NULL && prefixes.from_size != 0U) ||
        (prefixes.to == NULL && prefixes.to_size != 0U)) {
        return failed_text(MANO_ERR_INVALID);
    }

    if (value_size == 0U) {
        const mano_text_result_t empty = {MANO_OK, NULL};
        return empty;
    }

    mano_text_builder_t builder;

    mano_text_builder_init(&builder);
    mano_status_t status = MANO_OK;

    if (prefixes.from_size != 0U && value_size >= prefixes.from_size &&
        memcmp(value, prefixes.from, prefixes.from_size) == 0) {
        status =
            mano_text_builder_append(&builder, prefixes.to, prefixes.to_size);

        if (status == MANO_OK) {
            status =
                mano_text_builder_append(&builder, value + prefixes.from_size,
                                         value_size - prefixes.from_size);
        }
    } else {
        status = mano_text_builder_append(&builder, value, value_size);
    }

    if (status != MANO_OK) {
        mano_text_builder_release(&builder);
        return failed_text(status);
    }

    return mano_text_builder_finish(&builder);
}

bool mano_rename_directory(const char *from, size_t from_size, const char *to,
                           size_t to_size) {
    if (from == NULL || to == NULL) {
        return false;
    }

    if (from_size == to_size && memcmp(from, to, from_size) == 0) {
        return true;
    }

    const mano_file_path_pair_t direct = {from, from_size, to, to_size};

    if (mano_file_io_rename(&direct) == MANO_OK) {
        return true;
    }

    const mano_text_result_t temporary = mano_file_temp_path(from, from_size);

    if (temporary.status != MANO_OK || temporary.text == NULL) {
        free(temporary.text);
        return false;
    }

    const size_t temporary_size = strlen(temporary.text);

    const mano_file_path_pair_t first = {from, from_size, temporary.text,
                                         temporary_size};

    const mano_file_path_pair_t second = {temporary.text, temporary_size, to,
                                          to_size};

    bool renamed = false;

    if (mano_file_io_rename(&first) == MANO_OK) {
        if (mano_file_io_rename(&second) == MANO_OK) {
            renamed = true;
        } else {
            const mano_file_path_pair_t back = {temporary.text, temporary_size,
                                                from, from_size};

            (void)mano_file_io_rename(&back);
        }
    }

    free(temporary.text);
    return renamed;
}
