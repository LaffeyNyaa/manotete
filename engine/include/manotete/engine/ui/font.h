#ifndef MANO_ENGINE_UI_FONT_H
#define MANO_ENGINE_UI_FONT_H

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"

/// Finds the system body font.
/// @return OK and the font path, which the caller frees, or ERR_ALLOC when the
/// path or a scan buffer cannot be allocated; a device with no usable font
/// yields an empty, NUL-terminated path.
mano_text_result_t mano_find_body_path(void);

/// Finds the system title font.
/// @return OK and the font path, which the caller frees, or ERR_ALLOC; a
/// device with one face yields the body path.
mano_text_result_t mano_find_title_path(void);

/// Finds the best CJK fallback face the font folders hold.
/// @return OK and the font path, which the caller frees, or ERR_ALLOC; an empty
/// path means the scan found nothing worth using.
mano_text_result_t mano_find_fallback_path(void);

#endif // MANO_ENGINE_UI_FONT_H
