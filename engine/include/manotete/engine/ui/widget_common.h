#ifndef MANO_ENGINE_UI_WIDGET_COMMON_H
#define MANO_ENGINE_UI_WIDGET_COMMON_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/anim_types.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/ui/color.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common_types.h"

/// Standard control row height shared by a screen binding a row and the widget
/// laying it out.
#define MANO_ROW_HEIGHT 36.0F

/// Card press feedback is slower than ordinary controls without changing their
/// shared press speed.
#define MANO_CARD_PRESS_SPEED 7.0F

/// Horizontal padding shared by the text field and the text area, so a caller
/// can size a box around a known number of text lines and measure the same
/// content box the widgets lay out in.
#define MANO_TEXT_BOX_PADDING_X 12.0F

/// Vertical counterpart of `MANO_TEXT_BOX_PADDING_X`.
#define MANO_TEXT_BOX_PADDING_Y 5.0F

/// Space left between two tabs of a strip, part of the widget's own layout so a
/// screen binding it never re-derives the distance.
#define MANO_TAB_STRIP_GAP 14.0F

/// The distance one wheel notch scrolls a region, shared by every scrolling
/// surface.
#define MANO_WHEEL_STEP 56.0F

/// How fast a hover share follows the pointer.
#define MANO_HOVER_SPEED 8.0F

/// How fast a press share follows the held state.
#define MANO_PRESS_SPEED 14.0F

/// How fast a control blends between its disabled and enabled looks.
#define MANO_ENABLE_SPEED 6.5F

/// How fast the painted scroll offset chases the wheel target.
#define MANO_SCROLL_RATE 22.0F

/// How close the painted scroll offset has to get before it snaps, instead of
/// easing a remaining sliver forever.
#define MANO_SCROLL_SNAP 0.05F

/// Zeroes `state` so a freshly bound widget never inherits a previous one's
/// caret, selection or scroll position.
void mano_widget_state_init(mano_widget_state_t *state);

/// Releases the blocks `state` owns and zeroes it; NULL is a no-op.
void mano_widget_state_release(mano_widget_state_t *state);

/// The opacity a modal paints itself with, clamped to the visible range, so the
/// backdrop and every widget of the dialog fade together.
/// @param opacity Requested opacity.
/// @return `opacity` clamped to [0, 1].
float mano_modal_alpha(float opacity);

/// Blends a text ladder: selection owns the top step, so it outranks hover
/// instead of adding to it, and a press sinks the result one step down the
/// ladder.
/// @param steps Rest, hover and selected text colors.
/// @param shares How far each state has eased.
/// @return The blended text color.
mano_color_t mano_widget_text_color(mano_text_steps_t steps,
                                    mano_state_shares_t shares);

/// Blends a filled control's faces and mixes the pressed step last, so a press
/// still reads on a control that is already hovered or selected.
/// @param steps Rest, hover, selected and pressed faces.
/// @param shares How far each state has eased.
/// @return The blended face color.
mano_color_t mano_widget_face_color(mano_face_steps_t steps,
                                    mano_state_shares_t shares);

/// Fades one idle color into its hover and pressed steps, for a control with no
/// selected step of its own to climb to.
/// @return The blended color.
mano_color_t mano_widget_with_state(mano_color_t base, mano_color_t hover,
                                    mano_color_t press, float hover_amount,
                                    float press_amount);

/// The content box a text widget lays its text out in, inset by the padding
/// every editor shares, so a caller sizing a field and the widget drawing it
/// agree on where the text sits.
mano_rect_t mano_text_content_box(mano_rect_t box);

/// @return Selection range of the two carets, in either order.
mano_text_selection_t mano_selection_span(size_t caret, size_t anchor);

/// Drops the carriage return a platform clipboard or input method puts before
/// every newline, because a wrapped row only knows '\n' and would paint the
/// carriage return as an unknown glyph.
/// @return OK and the cleaned text, which the caller frees; ERR_ALLOC when it
/// cannot be allocated.
mano_text_result_t mano_strip_carriage_returns(const char *text, size_t size);

/// The command `key` names, or `NONE` when Ctrl is not held or the key names no
/// command, so the same key still types normally.
mano_edit_command_t mano_edit_command_of(mano_key_event_t key);

/// The box a floating panel asks for inside `viewport`; pure geometry, so a
/// caller can hit-test the same box the widget paints.
/// @param viewport Whole window in dp.
/// @param request Wanted size and margin.
/// @return The clamped, centered panel box.
mano_rect_t mano_panel_box(mano_rect_t viewport, mano_panel_request_t request);

/// The box of a dropdown option panel below (or, near the bottom, above) the
/// value button that opened it.
/// @param viewport Whole window in dp.
/// @param shown Eased reveal of the panel, from 0 closed to 1 open.
/// @param value_box Box of the value button.
/// @param option_count Number of options the panel holds.
/// @return The panel box.
mano_rect_t mano_dropdown_panel_rect(mano_rect_t viewport, float shown,
                                     mano_rect_t value_box,
                                     size_t option_count);

/// The `dropdown_panel_rect` form taking the raw reveal share instead of the
/// eased offset.
mano_rect_t mano_dropdown_panel_box(mano_rect_t viewport, mano_rect_t value_box,
                                    size_t option_count, float reveal);

#endif // MANO_ENGINE_UI_WIDGET_COMMON_H
