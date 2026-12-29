#ifndef MANO_ENGINE_CORE_FORMAT_H
#define MANO_ENGINE_CORE_FORMAT_H

#include <stdarg.h>

#include "manotete/engine/core/text_result_types.h"

/// Renders `template_text` with `printf` conventions, so a localized table
/// spells its placeholders the way the C library already reads them: `%s` takes
/// a NUL-terminated text, `%.*s` takes an `int` length and a borrowed text,
/// `%u` / `%04x` / `%08x` take an `unsigned int`, `%d` an `int`, `%lld` a
/// `long long` and `%f` a `double`. The arguments must match the template
/// conversions exactly.
/// @param template_text NUL-terminated template; NULL renders an empty text.
/// @param args Arguments consumed by the template's conversions.
/// @return OK and the rendered text, which the caller frees; ERR_INVALID when
/// the template is malformed, or ERR_ALLOC.
mano_text_result_t mano_format_render(const char *template_text, ...);

/// The `va_list` form of `mano_format_render`, for a caller
/// that already holds the argument list.
/// @param template_text NUL-terminated template; NULL renders an empty text.
/// @param args Arguments consumed by the template's conversions.
/// @return OK and the rendered text, which the caller frees; ERR_INVALID when
/// the template is malformed, or ERR_ALLOC.
mano_text_result_t mano_format_render_va(const char *template_text,
                                         va_list args);

#endif // MANO_ENGINE_CORE_FORMAT_H
