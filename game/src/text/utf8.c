#include "manotete/game/text/utf8.h"

#include <stddef.h>

#include "manotete/engine/core/utf8.h"

size_t mano_text_utf8_prefix_length(const char *text, size_t size,
                                    size_t room) {
    const size_t limit = room < size ? room : size;

    if (limit == size) {
        return limit;
    }

    // Starting one byte past the budget snaps a mid-code-point cut back to the
    // lead byte of the code point that straddles it, and keeps a boundary cut.
    return mano_utf8_previous(text, size, limit + 1U);
}
