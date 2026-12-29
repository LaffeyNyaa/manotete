#include "manotete/engine/core/format.h"

#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

// The first pass sizes the text with a NULL destination and the second fills
// it, so a caller never guesses a capacity.
static mano_text_result_t render_v(const char *template_text, va_list args) {
    const char *source = template_text == NULL ? "" : template_text;

    va_list measure;
    va_copy(measure, args);
    const int needed = vsnprintf(NULL, 0U, source, measure);
    va_end(measure);

    if (needed < 0) {
        return (mano_text_result_t){MANO_ERR_INVALID, NULL};
    }

    char *text = malloc((size_t)needed + 1U);

    if (text == NULL) {
        return (mano_text_result_t){MANO_ERR_ALLOC, NULL};
    }

    va_list fill;
    va_copy(fill, args);
    const int written = vsnprintf(text, (size_t)needed + 1U, source, fill);
    va_end(fill);

    if (written < 0 || written != needed) {
        free(text);
        return (mano_text_result_t){MANO_ERR_INVALID, NULL};
    }

    return (mano_text_result_t){MANO_OK, text};
}

mano_text_result_t mano_format_render(const char *template_text, ...) {
    va_list args;
    va_start(args, template_text);
    const mano_text_result_t result = render_v(template_text, args);
    va_end(args);
    return result;
}

mano_text_result_t mano_format_render_va(const char *template_text,
                                         va_list args) {
    return render_v(template_text, args);
}
