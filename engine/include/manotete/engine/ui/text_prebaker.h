#ifndef MANO_ENGINE_UI_TEXT_PREBAKER_H
#define MANO_ENGINE_UI_TEXT_PREBAKER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/ui/font_set.h"
#include "manotete/engine/ui/text_rasterizer_types.h"
#include "manotete/engine/ui/types.h"

/// Rasterizes queued glyphs on background threads, so the frame loop only
/// packs finished images instead of waiting for FreeType. The handle is opaque
/// and owns its workers and queues; `fonts` must outlive it.
typedef struct mano_text_prebaker mano_text_prebaker_t;

/// Creates `worker_count` workers sharing `fonts`, which each opens its own
/// faces on the same bytes.
/// @param worker_count Number of workers, clamped to at least one.
/// @param fonts The font set to read; borrowed for the prebaker's lifetime.
/// @return The prebaker, or NULL when it cannot be allocated or started.
mano_text_prebaker_t *mano_text_prebaker_create(int worker_count,
                                                const mano_font_set_t *fonts);

/// Stops every worker and releases the prebaker; NULL is a no-op.
void mano_text_prebaker_destroy(mano_text_prebaker_t *prebaker);

/// Queues one glyph; a glyph already queued or being baked is dropped, so
/// asking twice never costs a second bake.
void mano_text_prebaker_request(mano_text_prebaker_t *prebaker,
                                mano_font_face_t face, uint32_t codepoint);

/// @param out Receives one finished glyph, whose texels are `malloc`ed and
/// owned by the caller, who releases it with `mano_baked_glyph_release`.
/// @return True when a glyph was taken, false when none has finished.
bool mano_text_prebaker_take(mano_text_prebaker_t *prebaker,
                             mano_baked_glyph_t *out);

#endif // MANO_ENGINE_UI_TEXT_PREBAKER_H
