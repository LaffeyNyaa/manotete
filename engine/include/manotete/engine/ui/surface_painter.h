#ifndef MANO_ENGINE_UI_SURFACE_PAINTER_H
#define MANO_ENGINE_UI_SURFACE_PAINTER_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/color.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/frame_metrics.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/scroll_metrics_types.h"
#include "manotete/engine/ui/surfaces.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"

/// The glyph atlas and layout cache that paints text; owned by the UI context.
typedef struct mano_text_engine mano_text_engine_t;

/// The drawing primitives shared by every widget and screen: panels, rules,
/// labels, progress bars, scrollbars, carets and the modal backdrop. The handle
/// is opaque and owned by the frame.
typedef struct mano_surface_painter mano_surface_painter_t;

/// @param target Draw list the painter records into; may be NULL.
/// @param engine Text engine painting labels; may be NULL.
/// @param metrics Geometry and timing of the frame; borrowed and must outlive
/// the painter.
/// @return The painter, or NULL when it cannot be allocated.
mano_surface_painter_t *
mano_surface_painter_create(mano_draw_list_t *target,
                            mano_text_engine_t *engine,
                            const mano_frame_metrics_t *metrics);

/// Releases `painter`; NULL is a no-op.
void mano_surface_painter_destroy(mano_surface_painter_t *painter);

/// Paints a rounded panel: a flat fill framed by a 1dp border, both faded by
/// `opacity`. The engine had no ordinary panel primitive, so every screen
/// re-derived the same fill_rounded + stroke pair by hand.
void mano_surface_painter_panel_surface(mano_surface_painter_t *painter,
                                        mano_rect_t box, mano_panel_look_t look,
                                        float opacity);

/// Draws a 1dp horizontal rule starting at `at` and running `length` wide.
/// @param at Start point in dp.
/// @param length Rule length in dp.
void mano_surface_painter_divider_h(mano_surface_painter_t *painter,
                                    mano_point_t at, float length,
                                    mano_color_t line, float opacity);

/// Records `text` inside `box` through the text engine.
void mano_surface_painter_draw_text(mano_surface_painter_t *painter,
                                    mano_rect_t box, const char *text,
                                    size_t size,
                                    const mano_text_style_t *style);

/// Draws a single line of text centered in `box`.
void mano_surface_painter_label_centered(mano_surface_painter_t *painter,
                                         mano_rect_t box, const char *label,
                                         size_t label_size, int size,
                                         mano_color_t tint);

/// Paints the shared progress bar across `box`.
void mano_surface_painter_progress_bar(mano_surface_painter_t *painter,
                                       mano_rect_t box, float fraction);

/// Paints the full-viewport dim layer under a modal.
/// @param opacity Fades the backdrop with its dialog, clamped to [0, 1].
void mano_surface_painter_modal_backdrop(mano_surface_painter_t *painter,
                                         float opacity);

/// Paints a surface's scrollbar through the one shared path so a dropdown, a
/// scroll region and the text area's own bar never drift apart.
void mano_surface_painter_draw_scrollbar(mano_surface_painter_t *painter,
                                         mano_widget_state_t *state,
                                         mano_scroll_metrics_t metrics,
                                         mano_scrollbar_view_t view, bool hot,
                                         bool dragging);

/// Paints the bar with explicit hover and drag shares.
void mano_surface_painter_paint_scrollbar(mano_surface_painter_t *painter,
                                          mano_scroll_metrics_t metrics,
                                          mano_scrollbar_view_t view,
                                          float hover, float drag);

/// Paints the text caret inside `caret_box`.
/// @param blink Blink phase; a fully faded caret draws nothing.
/// @param alpha Opacity multiplier of the caret.
void mano_surface_painter_draw_caret(mano_surface_painter_t *painter,
                                     mano_rect_t caret_box, float blink,
                                     float alpha);

/// @return The draw list the painter records into.
mano_draw_list_t *mano_surface_painter_draw(mano_surface_painter_t *painter);

/// @return The text engine the painter labels with.
mano_text_engine_t *mano_surface_painter_text(mano_surface_painter_t *painter);

/// @return The text engine the painter labels with.
const mano_text_engine_t *
mano_surface_painter_text_const(const mano_surface_painter_t *painter);

/// @return The whole window in dp.
mano_rect_t
mano_surface_painter_viewport(const mano_surface_painter_t *painter);

#endif // MANO_ENGINE_UI_SURFACE_PAINTER_H
