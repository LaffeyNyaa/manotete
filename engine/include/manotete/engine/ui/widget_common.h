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

/// One key press queued for the frame the screen reads.
typedef struct mano_key_event {
    uint32_t keycode;
    uint16_t modifiers;
    bool repeat;
} mano_key_event_t;

/// One state of a multi-line text area kept for undo: snapshots are stored
/// instead of inverse edits because an edit can replace an arbitrary range, and
/// their bounded count keeps the memory flat. `text` is `malloc`ed and owned by
/// the snapshot.
typedef struct mano_text_edit_snapshot {
    char *text;
    size_t size;
    size_t capacity;
    size_t caret;
    size_t anchor;
} mano_text_edit_snapshot_t;

/// The past states a multi-line area can undo; the editor bounds the count so
/// the memory stays flat.
typedef struct mano_text_edit_snapshots {
    mano_text_edit_snapshot_t *items;
    size_t count;
    size_t capacity;
} mano_text_edit_snapshots_t;

/// The source bytes one visual row of a wrapped run covers, so a selection
/// paints row by row without rescanning the run for every row.
typedef struct mano_row_byte_span {
    size_t begin;
    size_t end;
} mano_row_byte_span_t;

/// The source spans of a laid-out run's rows, rebuilt only when the layout it
/// was measured on changes.
typedef struct mano_row_byte_spans {
    mano_row_byte_span_t *items;
    size_t count;
    size_t capacity;
} mano_row_byte_spans_t;

/// State a widget keeps between frames, such as its hover animation or the
/// caret of a text field. Only aggregate POD fields: the registry owns the
/// block, and the three `malloc`ed members are released through
/// `mano_widget_state_release`.
typedef struct mano_widget_state {
    float hover;
    float press;

    /// Blends a widget's idle look into its selected or checked look, so a tab,
    /// a list row or a checkbox glides between the two color sets instead of
    /// switching hard on the frame the flag flips.
    float select;

    /// Where a tab strip's underline indicator paints. Position and width both
    /// ease toward the selected label, so a pick slides the bar instead of
    /// teleporting it; the flag records that the pair was seeded once.
    float indicator_x;

    float indicator_w;
    bool indicator_known;

    /// Eased shares of the scrollbar thumb's hover and drag tints, so the
    /// painted color interpolates through them instead of snapping.
    float bar_hover;

    float bar_drag;

    /// Blends the disabled colors into the enabled ones when a control becomes
    /// usable.
    float enabled;

    bool enabled_known;
    float focus;
    float reveal;

    /// The eased opacity the caret is painted with: it breathes while the field
    /// sits idle, restarts fully visible on input or a click, and fades out
    /// after the focus moves away.
    float caret_opacity;

    /// Position in the breathing blink, so the animation continues instead of
    /// restarting on every frame the field keeps the focus.
    float caret_phase;

    /// Whether the previous frame was focused, which tells a fresh focus from a
    /// continuing one so the blink restarts at full opacity.
    bool caret_focused;

    /// Counts down after a press on a text field, so a second press inside the
    /// window is a double click that selects a word.
    float click_timer;

    /// Where the pointer went down; extending a selection waits until the
    /// pointer really moves.
    mano_point_t press_position;

    /// The text the undo history below belongs to, refreshed only when the area
    /// itself edits the buffer; an idle frame neither compares nor copies it.
    char *history_text;

    size_t history_text_size;
    size_t history_text_capacity;
    bool history_text_valid;

    /// Past states of the text area that undo replays.
    mano_text_edit_snapshots_t undo;

    /// States redo replays after an undo, cleared once a new edit lands.
    mano_text_edit_snapshots_t redo;

    float scroll;

    /// The bullet string a password field paints, rebuilt only when the code
    /// point count of its text changes.
    char *mask;

    size_t mask_size;
    size_t mask_capacity;
    size_t mask_codepoints;

    /// The eased offset the dropdown panel paints, while `scroll` stays the
    /// wheel target, so a wheel step glides there instead of jumping.
    float scroll_shown;

    /// Where inside the grabbed scrollbar thumb the pointer went down, so the
    /// drag keeps that grip instead of centring the thumb under the finger.
    float scroll_grab;

    bool dragging;
    size_t caret;
    size_t anchor;

    /// Identity of the layout the row spans below were measured on, so a
    /// selection that merely stays put does not rescan the run every frame.
    uint64_t row_spans_layout_serial;

    bool row_spans_valid;
    mano_row_byte_spans_t row_spans;
} mano_widget_state_t;

/// Zeroes `state` so a freshly bound widget never inherits a previous one's
/// caret, selection or scroll position.
void mano_widget_state_init(mano_widget_state_t *state);

/// Releases the blocks `state` owns and zeroes it; NULL is a no-op.
void mano_widget_state_release(mano_widget_state_t *state);

/// Touch gestures recognized for the current frame, in dp.
typedef struct mano_touch_gesture {
    mano_point_t pan_delta;
    float zoom_scale;
    mano_point_t zoom_anchor;
    mano_point_t long_press_position;
    bool panning;
    bool pinching;
    bool long_pressed;
    bool suppress_click;
    bool tap_pending;
    bool finger_down;

    /// True on the frame a finger lifted (also after a canceled touch), so a
    /// long-press drag can end even though its synthetic click was suppressed.
    bool finger_released;
} mano_touch_gesture_t;

/// How a button paints, bundled so its options never land in the wrong slot.
typedef struct mano_button_style {
    bool primary;

    /// Paints a destructive action, such as deleting or removing a voice.
    bool danger;

    bool disabled;
    int font_size;
    mano_text_align_t align;
    float alpha;

    /// Scales only the background fill's opacity, leaving the stroke and label
    /// on the full `alpha`. The share is applied after the opaque state blend,
    /// so the face stays constant across rest and hover while those colors
    /// still interpolate between themselves.
    float face_alpha;
} mano_button_style_t;

/// What a text field reports after it has consumed this frame's input.
typedef struct mano_text_input_result {
    bool changed;
    bool submitted;
    bool focused;
} mano_text_input_result_t;

/// Which characters a text field accepts from new input; `DIGITS` keeps only
/// ASCII '0'-'9' so a numeric field never holds text a plain number parser
/// would silently truncate.
typedef enum mano_text_charset {
    MANO_TEXT_CHARSET_ANY = 0,
    MANO_TEXT_CHARSET_DIGITS
} mano_text_charset_t;

/// What a scrolling region holds and how far into it the view sits; one value
/// so a region's content height and its offset can never be swapped.
typedef struct mano_scroll_view {
    float content_height;
    float offset;
} mano_scroll_view_t;

/// The size a floating panel asks for; zero width or height fills the frame
/// instead. `margin` keeps every edge clear of the frame border.
typedef struct mano_panel_request {
    float width;
    float height;
    float margin;
} mano_panel_request_t;

/// Who may take the wheel and the pan for a scrollable surface: a dropdown
/// panel paints above the screen, so only the pointer inside its own box
/// scrolls it, while a region also refuses the wheel an open popup or a focused
/// text area above it already owns.
typedef enum mano_scroll_scope {
    MANO_SCROLL_SCOPE_REGION = 0,
    MANO_SCROLL_SCOPE_POPUP
} mano_scroll_scope_t;

/// How far each eased control state has reached, all in [0, 1].
typedef struct mano_state_shares {
    float hover;
    float select;
    float press;
} mano_state_shares_t;

/// The three opaque text steps a control climbs: at rest, hovered, and the top
/// step it wears while selected or checked.
typedef struct mano_text_steps {
    mano_color_t rest;
    mano_color_t hover;
    mano_color_t lit;
} mano_text_steps_t;

/// The four opaque faces a control blends between: at rest, hovered, while
/// selected or checked, and the step it lands on while held.
typedef struct mano_face_steps {
    mano_color_t rest;
    mano_color_t hover;
    mano_color_t lit;
    mano_color_t press;
} mano_face_steps_t;

/// How far a scrollbar's surface is scrolled to and how faint the bar paints.
typedef struct mano_scrollbar_view {
    float offset;
    float alpha;
} mano_scrollbar_view_t;

/// The byte range a selection covers, low end first; a field paints, cuts and
/// reports a selection through the same range.
typedef struct mano_text_selection {
    size_t begin;
    size_t end;
} mano_text_selection_t;

/// The caret fade and the selection flag a text field paints with; both editors
/// feed the shared blink the same signals, so the two never drift apart.
typedef struct mano_caret_paint {
    bool selecting;
    float blink;
} mano_caret_paint_t;

/// The editing shortcut a key press asks for; the single-line field and the
/// multi-line area read the same keys, so Ctrl+A/C/X/V behave alike in both.
typedef enum mano_edit_command {
    MANO_EDIT_COMMAND_NONE = 0,
    MANO_EDIT_COMMAND_SELECT_ALL,
    MANO_EDIT_COMMAND_COPY,
    MANO_EDIT_COMMAND_CUT,
    MANO_EDIT_COMMAND_PASTE,
    MANO_EDIT_COMMAND_UNDO,
    MANO_EDIT_COMMAND_REDO
} mano_edit_command_t;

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
