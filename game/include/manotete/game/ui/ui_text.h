#ifndef MANO_GAME_UI_UI_TEXT_H
#define MANO_GAME_UI_UI_TEXT_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/text_buffer_types.h"

/// Returns a malloc'ed NUL-terminated copy of `text`, or NULL on failure. A
/// NULL `text` duplicates as the empty string.
char *mano_ui_text_duplicate(const char *text, size_t size);

/// Replaces the owned text of `*slot` with a copy of `text`, freeing the old
/// block only after the new one was allocated.
/// @return True on success; false leaves `*slot` unchanged.
bool mano_ui_text_replace(char **slot, const char *text, size_t size);

/// Copies `text` into `buffer`, keeping it NUL-terminated and reusable by the
/// text field widget, which may realloc it on later edits.
bool mano_ui_text_set(mano_text_buffer_t *buffer, const char *text,
                      size_t size);

#endif // MANO_GAME_UI_UI_TEXT_H
