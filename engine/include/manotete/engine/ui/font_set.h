#ifndef MANO_ENGINE_UI_FONT_SET_H
#define MANO_ENGINE_UI_FONT_SET_H

#include <stdbool.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/ui/font_set_types.h"

/// Zeroes the set so a stack-allocated one can be passed straight in.
void mano_font_set_init(mano_font_set_t *fonts);

/// Releases every distinct blob and zeroes the set; NULL is a no-op.
void mano_font_set_release(mano_font_set_t *fonts);

/// @return True when the set holds at least one blob.
bool mano_font_set_empty(const mano_font_set_t *fonts);

/// Finds the three font files and reads each of them once, sharing one blob
/// between roles that name the same file.
/// @param out Receives the set; released with `mano_font_set_release`.
/// @return OK even when no font was found, ERR_ALLOC when a blob or a path
/// cannot be allocated, or ERR_INVALID for a NULL `out`.
mano_status_t mano_load_font_set(mano_font_set_t *out);

#endif // MANO_ENGINE_UI_FONT_SET_H
