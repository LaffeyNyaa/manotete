#ifndef MANO_ENGINE_UI_FRAME_H
#define MANO_ENGINE_UI_FRAME_H

#include <stdbool.h>
#include <stdint.h>

#include "manotete/engine/core/anim_types.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/focus_state.h"
#include "manotete/engine/ui/frame_metrics.h"
#include "manotete/engine/ui/frame_types.h"
#include "manotete/engine/ui/keyboard_input.h"
#include "manotete/engine/ui/pointer_input.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/widget_common.h"

/// The per-frame drawing and input state every widget reads and writes. State
/// is split by responsibility into composable sub-objects. The handle is opaque
/// and owned by the UI context.
typedef struct mano_frame mano_frame_t;

/// The shared drawing primitives of a frame; owned by the frame.
typedef struct mano_surface_painter mano_surface_painter_t;

/// The button widget of a frame; owned by the frame.
typedef struct mano_button_widget mano_button_widget_t;

/// The single-line text field widget of a frame; owned by the frame.
typedef struct mano_text_field_widget mano_text_field_widget_t;

/// The multi-line text area widget of a frame; owned by the frame.
typedef struct mano_text_area_widget mano_text_area_widget_t;

/// The scroll widget of a frame; owned by the frame.
typedef struct mano_scroll_widget mano_scroll_widget_t;

/// The dropdown widget of a frame; owned by the frame.
typedef struct mano_dropdown_widget mano_dropdown_widget_t;

/// The tab strip widget of a frame; owned by the frame.
typedef struct mano_tab_strip_widget mano_tab_strip_widget_t;

/// The layout and scroll-depth helper of a frame; owned by the frame.
typedef struct mano_layout_engine mano_layout_engine_t;

/// The per-widget state store of a frame; owned by the frame.
typedef struct mano_widget_registry mano_widget_registry_t;

/// The deferred popup and readout queues of a frame; owned by the frame.
typedef struct mano_deferred_layers mano_deferred_layers_t;

/// @return An empty frame with no render targets bound, or NULL when it cannot
/// be allocated.
mano_frame_t *mano_frame_create(void);

/// Releases `frame` and every sub-object it owns; NULL is a no-op.
void mano_frame_destroy(mano_frame_t *frame);

/// Binds the render targets for the lifetime of the context that owns this
/// frame, and wires the surface painter and every widget family to them.
void mano_frame_attach(mano_frame_t *frame, mano_render_targets_t targets);

/// Resets the per-frame input and scroll depth from the platform queue.
void mano_frame_start(mano_frame_t *frame, mano_frame_begin_t input);

/// Whether the pointer is over an interactive area. The hit is narrowed to the
/// draw list's active clip, so a control a scroll region has already painted
/// past cannot answer the pointer from where it is no longer shown; with no
/// clip in effect the whole viewport is live.
bool mano_frame_hot(const mano_frame_t *frame, mano_rect_t area);

/// Advances a hover or press animation toward its target; reports whether the
/// value still changes.
bool mano_frame_approach(mano_frame_t *frame, float *value,
                         mano_anim_glide_t goal);

/// @return True for the first non-repeated press of `keycode`.
bool mano_frame_consume_key(mano_frame_t *frame, uint32_t keycode);

/// Whether the pointer sits in a scrollbar's hit band of a surface that takes
/// input this frame.
bool mano_frame_scrollbar_hot(const mano_frame_t *frame,
                              mano_scroll_metrics_t metrics, bool enabled);

/// @return The persistent state of widget `id`, zeroed on its first frame.
mano_widget_state_t *mano_frame_state(mano_frame_t *frame, mano_widget_id_t id);

/// Drops every widget state, the press, focus and touch owners, the queued
/// popups, the scroll depth and the claimed wheel areas, as a screen switch
/// does.
void mano_frame_clear_widgets(mano_frame_t *frame);

/// @return The shared drawing primitives.
mano_surface_painter_t *mano_frame_surfaces(mano_frame_t *frame);

/// @return The button widget.
mano_button_widget_t *mano_frame_buttons(mano_frame_t *frame);

/// @return The single-line text field widget.
mano_text_field_widget_t *mano_frame_text_fields(mano_frame_t *frame);

/// @return The multi-line text area widget.
mano_text_area_widget_t *mano_frame_text_areas(mano_frame_t *frame);

/// @return The scroll widget.
mano_scroll_widget_t *mano_frame_scrolling(mano_frame_t *frame);

/// @return The dropdown widget.
mano_dropdown_widget_t *mano_frame_dropdowns(mano_frame_t *frame);

/// @return The tab strip widget.
mano_tab_strip_widget_t *mano_frame_tab_strips(mano_frame_t *frame);

/// @return The layout and scroll-depth helper.
mano_layout_engine_t *mano_frame_layout(mano_frame_t *frame);

/// @return The geometry and timing of this frame. Named `_metrics_of` because
/// the type `mano_frame_metrics_t` already owns the plain name.
mano_frame_metrics_t *mano_frame_metrics_of(mano_frame_t *frame);

/// @return The pointer and touch input of this frame.
mano_pointer_input_t *mano_frame_pointer(mano_frame_t *frame);

/// @return The keyboard and input-method text of this frame.
mano_keyboard_input_t *mano_frame_keys(mano_frame_t *frame);

/// @return The interaction gates and owners of this frame.
mano_focus_state_t *mano_frame_focus(mano_frame_t *frame);

/// @return The per-widget state store.
mano_widget_registry_t *mano_frame_registry(mano_frame_t *frame);

/// @return The deferred popup and readout queues.
mano_deferred_layers_t *mano_frame_deferred(mano_frame_t *frame);

/// @return The shared drawing primitives; NULL before `attach`.
const mano_surface_painter_t *
mano_frame_surfaces_const(const mano_frame_t *frame);

/// @return The geometry and timing of this frame.
const mano_frame_metrics_t *
mano_frame_metrics_of_const(const mano_frame_t *frame);

/// @return The pointer and touch input of this frame.
const mano_pointer_input_t *mano_frame_pointer_const(const mano_frame_t *frame);

/// @return The keyboard and input-method text of this frame.
const mano_keyboard_input_t *mano_frame_keys_const(const mano_frame_t *frame);

/// @return The interaction gates and owners of this frame.
const mano_focus_state_t *mano_frame_focus_const(const mano_frame_t *frame);

#endif // MANO_ENGINE_UI_FRAME_H
