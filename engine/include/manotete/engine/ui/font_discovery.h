#ifndef MANO_ENGINE_UI_FONT_DISCOVERY_H
#define MANO_ENGINE_UI_FONT_DISCOVERY_H

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"

/// The first known body font that exists, or the best face the folder scan
/// finds.
/// @return OK and the font path, which the caller frees, or ERR_ALLOC; an empty
/// path means this machine has no usable font.
mano_text_result_t mano_font_discovery_body(void);

/// The first known title font that exists, falling back to the body font so a
/// device with one face still has both roles.
/// @return OK and the font path, which the caller frees, or ERR_ALLOC.
mano_text_result_t mano_font_discovery_title(void);

/// The best face the folder scan finds, ignoring the known name lists, which
/// is the face a code point the body font lacks is drawn from.
/// @return OK and the font path, which the caller frees, or ERR_ALLOC; an empty
/// path means the scan found nothing.
mano_text_result_t mano_font_discovery_fallback(void);

#endif // MANO_ENGINE_UI_FONT_DISCOVERY_H
