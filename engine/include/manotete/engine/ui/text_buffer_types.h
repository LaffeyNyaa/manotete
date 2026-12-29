#ifndef MANO_ENGINE_UI_TEXT_BUFFER_TYPES_H
#define MANO_ENGINE_UI_TEXT_BUFFER_TYPES_H

#include <stddef.h>

/// The text a text field or text area edits in place. The caller owns the
/// `malloc`ed, NUL-terminated block and frees it with `free`; the widget
/// reallocs it when an edit needs more room and writes the new size and
/// capacity back, so the three values that always travel together are bundled
/// into one POD instead of three adjacent arguments. A zero block with `data`
/// NULL and a zero capacity is a valid empty text; an edit that cannot grow it
/// fails without touching it.
typedef struct mano_text_buffer {
    char *data;

    /// Byte length of the text, excluding the NUL terminator.
    size_t size;

    /// Bytes allocated for `data`, NUL terminator included.
    size_t capacity;
} mano_text_buffer_t;

#endif // MANO_ENGINE_UI_TEXT_BUFFER_TYPES_H
