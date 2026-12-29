#ifndef MANO_ENGINE_UI_TAB_STRIP_WIDGET_H
#define MANO_ENGINE_UI_TAB_STRIP_WIDGET_H

#include <stddef.h>

#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/tab_strip_widget_types.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"

/// The underline strip of tabs that switches one view of a screen. The handle
/// is opaque and belongs to the frame that owns it.
typedef struct mano_tab_strip_widget mano_tab_strip_widget_t;

/// The per-frame input and painting state; owned by the UI context.
typedef struct mano_frame mano_frame_t;

/// The shared drawing primitives of a frame; owned by the frame.
typedef struct mano_surface_painter mano_surface_painter_t;

/// Creates the tab strip widget bound to `frame` and `painter`, which must
/// outlive it.
/// @return The new widget, or NULL when it cannot be allocated.
mano_tab_strip_widget_t *
mano_tab_strip_widget_create(mano_frame_t *frame,
                             mano_surface_painter_t *painter);

/// Releases `widget`; NULL is a no-op.
void mano_tab_strip_widget_destroy(mano_tab_strip_widget_t *widget);

/// Lays out and draws a strip of tabs, each at its measured width, left aligned
/// in `row`; the strip falls back to equal slices of itself instead when the
/// row cannot hold the measured strip, so a narrow window shrinks every tab
/// together rather than pushing the last one out of reach. Each tab animates
/// its own hover, press and selection, and the underline glides toward the
/// chosen label instead of flying in on the strip's first frame.
/// @param selected Selected tab index; a value outside the strip leaves the
/// underline where it was.
/// @param labels Borrowed tab labels, in strip order.
/// @param count Number of labels; zero draws nothing.
/// @param gap Space between two tabs, in dp.
/// @return Index of the tab whose press completed this frame, or -1.
int mano_tab_strip_widget_tabs(mano_tab_strip_widget_t *widget,
                               mano_widget_id_t id, mano_rect_t row,
                               int selected, const mano_tab_label_t *labels,
                               size_t count, float gap);

#endif // MANO_ENGINE_UI_TAB_STRIP_WIDGET_H
