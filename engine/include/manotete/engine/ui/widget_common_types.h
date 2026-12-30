#ifndef MANO_ENGINE_UI_WIDGET_COMMON_TYPES_H
#define MANO_ENGINE_UI_WIDGET_COMMON_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/ui/color.h"
#include "manotete/engine/ui/rect_types.h"
#include "manotete/engine/ui/ui_types.h"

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

#endif // MANO_ENGINE_UI_WIDGET_COMMON_TYPES_H
