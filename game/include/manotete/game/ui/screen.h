#ifndef MANO_GAME_UI_SCREEN_H
#define MANO_GAME_UI_SCREEN_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/text_buffer_types.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/screen_types.h"

/// Height of the header row on every page, in dp.
#define MANO_SCREEN_HEADER_HEIGHT 40.0F

#define MANO_SCREEN_PAGE_PADDING_X 20.0F
#define MANO_SCREEN_PAGE_PADDING_Y 18.0F

/// Distance from the page's right edge to the right edge of a header action,
/// keeping the frame rate readout of the corner clear.
#define MANO_SCREEN_HEADER_ACTION_MARGIN 96.0F

/// The toolkit centres a 16dp caption 2dp above the reference layout's block
/// field row, so block rows nudge the caption box down while flex rows do not.
#define MANO_SCREEN_FIELD_CAPTION_SHIFT 2.0F

/// @return The whole page area inside the frame's padding.
mano_rect_t mano_screen_page_area(const mano_frame_t *frame);

/// @return The page area below the header row, with `gap` between the two.
mano_rect_t mano_screen_page_body(const mano_frame_t *frame, float gap);

/// @return The panel, scroll and content boxes of a page body.
mano_page_boxes_t mano_screen_page_panel_boxes(const mano_frame_t *frame,
                                               mano_page_insets_t insets);

/// @return The box of a right-aligned header action of `width`.
mano_rect_t mano_screen_header_action_box(const mano_frame_t *frame,
                                          float width);

/// @return The width a button needs for `label` of `label_size` bytes; the
/// script editor passes its narrower padding.
float mano_screen_button_width(const mano_frame_t *frame, const char *label,
                               size_t label_size,
                               mano_button_metrics_t metrics);

/// @return The button box at `at` sized for `label` of `label_size` bytes.
mano_rect_t mano_screen_button_box(const mano_frame_t *frame, mano_point_t at,
                                   const char *label, size_t label_size,
                                   mano_button_metrics_t metrics);

/// The text of a fixed char buffer up to its null terminator.
/// @return OK and the borrowed-length text, or ERR_ALLOC.
mano_text_result_t mano_screen_buffer_text(const char *buffer, size_t capacity);

/// Writes `value` of `size` bytes into a fixed char buffer, truncating it on
/// a UTF-8 boundary and keeping the null terminator.
void mano_screen_store_text(char *buffer, size_t capacity, const char *value,
                            size_t size);

/// Renders `format` with printf conversions into a fixed char buffer, clearing
/// it when the conversion fails.
void mano_screen_store_formatted(char *buffer, size_t capacity,
                                 const char *format, ...);

/// @return True when Escape or Android Back was pressed this frame.
bool mano_screen_escape_pressed(const mano_frame_t *frame);

/// @return True when Return or Keypad Enter was pressed this frame.
bool mano_screen_enter_pressed(const mano_frame_t *frame);

/// Consumes Escape or Android Back for the topmost layer handling it.
bool mano_screen_consume_escape(const mano_frame_t *frame);

/// Consumes Return or Keypad Enter for the topmost layer handling it.
bool mano_screen_consume_enter(const mano_frame_t *frame);

/// Advances `value` by one frame's delta time when it has not settled.
void mano_screen_advance_fade(const mano_frame_t *frame,
                              const mano_fade_t *value);

/// Draws a page panel's fill and border, shared by every list and edit page.
void mano_screen_page_panel(const mano_frame_t *frame, mano_rect_t box);

/// Draws a right-aligned header action and reports whether it was pressed.
bool mano_screen_draw_header_action(const mano_frame_t *frame,
                                    mano_widget_id_t id, const char *label,
                                    size_t label_size);

/// Draws the back button and title row; Escape goes through the same path once
/// the screen below has not consumed it.
/// @return True when the back button or Escape was pressed.
bool mano_screen_page_header(const mano_frame_t *frame, const char *title,
                             size_t title_size, bool back_enabled, float alpha);

/// Draws one line of text and returns the height it used.
float mano_screen_label(const mano_frame_t *frame, mano_rect_t box,
                        const char *text, size_t text_size, int size,
                        mano_color_t tint, mano_text_align_t align);

/// Draws one line of text shortened to `box`'s width, so a message longer than
/// its row ends in an ellipsis instead of painting over the next control.
float mano_screen_label_elided(const mano_frame_t *frame, mano_rect_t box,
                               const char *text, size_t text_size, int size,
                               mano_color_t tint, mano_text_align_t align);

/// Draws a small secondary caption, shifted by `shift` dp, shortened with a
/// trailing ellipsis when it overflows `box`.
void mano_screen_field_label(const mano_frame_t *frame, mano_rect_t box,
                             const char *text, size_t text_size, float alpha,
                             float shift);

/// Draws an image scaled to cover `box`, clipped by it.
void mano_screen_draw_image(const mano_frame_t *frame,
                            const mano_image_t *asset, mano_rect_t box,
                            mano_image_style_t style);

/// Draws a single-line text field backed by `text` and reports what it
/// consumed. The buffer stays authoritative so network values reach the field
/// on the next frame it draws.
mano_text_input_result_t
mano_screen_text_field(const mano_frame_t *frame, mano_widget_id_t id,
                       mano_rect_t box, const mano_text_buffer_t *text,
                       size_t max_length, float opacity,
                       mano_text_charset_t charset);

/// Draws a single-line text field whose text and input composition paint in
/// `tint`, such as a character's theme color; focus, caret, selection and
/// scrolling match `mano_screen_text_field`.
mano_text_input_result_t
mano_screen_text_field_tinted(const mano_frame_t *frame, mano_widget_id_t id,
                              mano_rect_t box, const mano_text_buffer_t *text,
                              size_t max_length, float opacity,
                              mano_text_charset_t charset, mano_color_t tint);

#endif // MANO_GAME_UI_SCREEN_H
