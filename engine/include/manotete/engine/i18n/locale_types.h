#ifndef MANO_ENGINE_I18N_LOCALE_TYPES_H
#define MANO_ENGINE_I18N_LOCALE_TYPES_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"

/// A selectable language: its code and its localized display name. Both texts
/// are NUL-terminated and borrowed from the owning
/// `mano_locale_t`; `name` is relabelled whenever that locale
/// changes language.
typedef struct mano_language_option {
    const char *code;
    const char *name;
} mano_language_option_t;

/// The outcome of collecting code points. `points` is allocated by the callee
/// and released by the caller with `free`; it holds `count` values in ascending
/// order without duplicates and is NULL whenever `status` is not OK.
typedef struct mano_codepoints_result {
    mano_status_t status;
    uint32_t *points;
    size_t count;
} mano_codepoints_result_t;

#endif // MANO_ENGINE_I18N_LOCALE_TYPES_H
