#ifndef MANO_ENGINE_UI_TEXT_ENGINE_H
#define MANO_ENGINE_UI_TEXT_ENGINE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/text_layout_types.h"
#include "manotete/engine/ui/types.h"

/// Which end of an overlong single line `mano_text_engine_elide` keeps.
typedef enum mano_text_elide_side {
    MANO_TEXT_ELIDE_END = 0,
    MANO_TEXT_ELIDE_START
} mano_text_elide_side_t;

/// Lays out and paints text from the system fonts: it bakes glyphs into a
/// distance-field atlas once, breaks lines for the CJK and Latin scripts the
/// game ships in, and caches the measured layouts. The handle is opaque and
/// owned by the UI context.
typedef struct mano_text_engine mano_text_engine_t;

/// Creates a text engine on `target`, whose renderer must outlive it.
/// @return The engine, or NULL when the font set, atlas, bakers or layout cache
/// cannot be created.
mano_text_engine_t *mano_text_engine_create(mano_renderer_t *target);

/// Releases the engine and every object it owns; NULL is a no-op.
void mano_text_engine_destroy(mano_text_engine_t *engine);

/// Sets how many pixels one dp covers; glyphs stay in the cache because their
/// distance fields scale to any density.
void mano_text_engine_set_scale(mano_text_engine_t *engine,
                                float pixels_per_dp);

/// @return How many pixels one dp covers.
float mano_text_engine_scale(const mano_text_engine_t *engine);

/// @return Line box height in dp for `style`.
float mano_text_engine_line_height(const mano_text_engine_t *engine,
                                   const mano_text_style_t *style);

/// @return Single-line width in dp of `text` of `size` bytes.
float mano_text_engine_measure(mano_text_engine_t *engine, const char *text,
                               size_t size, const mano_text_style_t *style);

/// @return Height in dp of `text` of `size` bytes inside a box of `width` dp.
float mano_text_engine_measure_height(mano_text_engine_t *engine,
                                      const char *text, size_t size,
                                      const mano_text_style_t *style,
                                      float width);

/// The visual rows the text wraps into inside a box of `width` dp, borrowed
/// from the engine's layout cache. Callers release it with
/// `mano_text_engine_release_layout`.
const mano_text_layout_t *
mano_text_engine_layout(mano_text_engine_t *engine, const char *text,
                        size_t size, const mano_text_style_t *style,
                        float width);

/// Ends one caller's borrow of `layout`.
void mano_text_engine_release_layout(mano_text_engine_t *engine,
                                     const mano_text_layout_t *layout);

/// Draws `text` of `size` bytes inside `box` and returns the height occupied
/// in dp, counting code points already revealed by `style.reveal`.
float mano_text_engine_draw(mano_text_engine_t *engine, mano_draw_list_t *out,
                            const char *text, size_t size, mano_rect_t box,
                            const mano_text_style_t *style);

/// Shortens `text` of `size` bytes with an ellipsis so that it fits `width`.
/// The result is `malloc`ed, NUL-terminated and owned by the caller.
/// @return OK and the elided text, or ERR_ALLOC.
mano_status_t mano_text_engine_elide(mano_text_engine_t *engine,
                                     const char *text, size_t size,
                                     const mano_text_style_t *style,
                                     float width, mano_text_elide_side_t side,
                                     char **out);

/// @return Distance in dp from the text left edge to a caret before
/// `byte_offset`.
float mano_text_engine_caret_offset(mano_text_engine_t *engine,
                                    const char *text, size_t size,
                                    const mano_text_style_t *style,
                                    size_t byte_offset);

/// @return Byte offset of the nearest character on a single line, on a
/// character boundary.
size_t mano_text_engine_caret_index(mano_text_engine_t *engine,
                                    const char *text, size_t size,
                                    const mano_text_style_t *style,
                                    float offset);

/// Drops every cached layout, for example after a language change.
void mano_text_engine_clear(mano_text_engine_t *engine);

/// Bakes the given code points right away, so the startup loading screen never
/// waits for a background bake.
void mano_text_engine_prebake_now(mano_text_engine_t *engine,
                                  const uint32_t *points, size_t count);

/// Queues the given code points plus the ASCII and symbols the interface
/// formats for background rasterization.
void mano_text_engine_begin_prebake(mano_text_engine_t *engine,
                                    const uint32_t *points, size_t count);

/// @return Fraction of queued glyphs already packed, in [0, 1].
float mano_text_engine_prebake_progress(const mano_text_engine_t *engine);

/// @return True while the background glyph queue still has work.
bool mano_text_engine_prebake_pending(const mano_text_engine_t *engine);

/// @return True when the startup queue was served entirely from the disk
/// cache; meaningful only right after `begin_prebake`.
bool mano_text_engine_prebake_cached(const mano_text_engine_t *engine);

/// Packs finished glyphs within `budget_microseconds`.
void mano_text_engine_advance_prebake(mano_text_engine_t *engine,
                                      uint64_t budget_microseconds);

/// Runs once per frame before anything is laid out: packs finished glyphs and
/// reopens the atlas when it ran out of pages during the previous frame.
void mano_text_engine_begin_frame(mano_text_engine_t *engine);

#endif // MANO_ENGINE_UI_TEXT_ENGINE_H
