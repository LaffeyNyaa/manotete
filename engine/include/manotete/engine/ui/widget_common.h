#ifndef MANOTETE_ENGINE_UI_WIDGET_COMMON_H
#define MANOTETE_ENGINE_UI_WIDGET_COMMON_H

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/text_layout.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"

namespace manotete::engine::ui {
/// Shared by a screen binding a row and the widget laying it out.
inline constexpr float row_height = 36.0F;

/// Card press feedback is slower than ordinary controls without changing their
/// shared press speed.
inline constexpr float card_press_speed = 7.0F;

/// Padding shared by the text field and the text area, so a caller can size a
/// box around a known number of text lines and measure the same content box
/// the widgets lay out in.
inline constexpr float text_box_padding_x = 12.0F;

inline constexpr float text_box_padding_y = 5.0F;

/// Space left between two tabs of a strip, part of the widget's own layout so a
/// screen binding it never re-derives the distance.
inline constexpr float tab_strip_gap = 14.0F;

/// The distance one wheel notch scrolls a region, shared by every scrolling
/// surface.
inline constexpr float wheel_step = 56.0F;

struct key_event {
    std::uint32_t keycode = 0;
    std::uint16_t modifiers = 0;
    bool repeat = false;
};

/// One state of a multi-line text area kept for undo: snapshots are stored
/// instead of inverse edits because an edit can replace an arbitrary range,
/// and their bounded count keeps the memory flat.
struct text_edit_snapshot {
    std::string text;
    std::size_t caret = 0;
    std::size_t anchor = 0;
};

/// State a widget keeps between frames, such as its hover animation or the
/// caret of a text field.
struct widget_state {
    float hover = 0.0F;
    float press = 0.0F;

    /// Blends a widget's idle look into its selected or checked look, so a
    /// tab, a list row or a checkbox glides between the two color sets instead
    /// of switching hard on the frame the flag flips.
    float select = 0.0F;

    /// Where a tab strip's underline indicator paints. Position and width both
    /// ease toward the selected label, so a pick slides the bar instead of
    /// teleporting it; the flag records that the pair was seeded once, so the
    /// first frame lands on the goal rather than flying in from its edge.
    float indicator_x = 0.0F;

    float indicator_w = 0.0F;

    bool indicator_known = false;

    /// Eased shares of the scrollbar thumb's hover and drag tints; the painted
    /// color interpolates through them instead of snapping.
    float bar_hover = 0.0F;

    float bar_drag = 0.0F;

    /// Blends the disabled colors into the enabled ones when a control becomes
    /// usable.
    float enabled = 1.0F;

    bool enabled_known = false;
    float focus = 0.0F;
    float reveal = 0.0F;

    /// The eased opacity the caret is painted with: it breathes while the field
    /// sits idle, restarts fully visible on input or a click, and fades out
    /// after the focus moves away.
    float caret_opacity = 0.0F;

    /// Position in the breathing blink, so the animation continues instead of
    /// restarting on every frame the field keeps the focus.
    float caret_phase = 0.0F;

    /// Whether the previous frame was focused, which tells a fresh focus from a
    /// continuing one so the blink restarts at full opacity.
    bool caret_focused = false;

    /// Counts down after a press on a text field, so a second press inside the
    /// window is a double click that selects a word.
    float click_timer = 0.0F;

    /// Where the pointer went down; extending a selection waits until the
    /// pointer really moves.
    point press_position{};

    /// The text the undo history below belongs to, refreshed only when the
    /// area itself edits the buffer; an idle frame neither compares nor copies
    /// it. Undo validates the snapshot lazily when the screen swapped the text.
    std::string history_text;

    bool history_text_valid = false;

    /// Past states of the text area that undo replays; the editor bounds their
    /// count so the memory stays flat.
    std::vector<text_edit_snapshot> undo;

    /// States redo replays after an undo, cleared once a new edit lands.
    std::vector<text_edit_snapshot> redo;

    float scroll = 0.0F;

    /// The bullet string a password field paints, rebuilt only when the code
    /// point count of its text changes.
    std::string mask;

    std::size_t mask_codepoints = static_cast<std::size_t>(-1);

    /// The eased offset the dropdown panel paints, while `scroll` stays the
    /// wheel target, so a wheel step glides there instead of jumping.
    float scroll_shown = 0.0F;

    /// Where inside the grabbed scrollbar thumb the pointer went down, so the
    /// drag keeps that grip: centering the thumb under the finger instead would
    /// throw the view by half a thumb every time a long thumb is caught.
    float scroll_grab = 0.0F;

    bool dragging = false;
    std::size_t caret = 0;
    std::size_t anchor = 0;

    /// The source span of every visual row of the multi-line area's selection,
    /// rebuilt only when the layout it was measured on changes, so a selection
    /// that merely stays put does not rescan the run every frame.
    std::shared_ptr<const text_detail::text_layout> row_spans_layout;

    std::vector<text_detail::row_byte_span> row_spans;
};

/// The destination and the rate of one eased animation, handed to `approach`
/// as a single value so a speed can never land in a target's slot.
struct glide {
    float target = 0.0F;
    float speed = 0.0F;
};

/// Touch gestures recognized for the current frame, in dp.
struct touch_gesture {
    point pan_delta{};
    float zoom_scale = 1.0F;
    point zoom_anchor{};
    point long_press_position{};
    bool panning = false;
    bool pinching = false;
    bool long_pressed = false;
    bool suppress_click = false;
    bool tap_pending = false;

    bool finger_down = false;

    /// True on the frame a finger lifted (also after a canceled touch), so a
    /// long-press drag can end even though its synthetic click was suppressed.
    bool finger_released = false;
};

struct button_style {
    bool primary = false;

    /// Paints a destructive action, such as deleting or removing a voice.
    bool danger = false;

    bool disabled = false;
    int font_size = 18;
    text_align align = text_align::Center;
    float alpha = 1.0F;

    /// Scales only the background fill's opacity, leaving the stroke and label
    /// on the full `alpha`. A control over live footage can keep a see-through
    /// face without dimming its outline or text; the share is applied after the
    /// opaque state blend, so the face stays constant across rest, hover and
    /// press while those colors still interpolate between themselves.
    float face_alpha = 1.0F;
};

/// What a text field reports after it has consumed this frame's input.
struct text_input_result {
    bool changed = false;
    bool submitted = false;
    bool focused = false;
};

/// Which characters a text field accepts from new input; `Digits` keeps only
/// ASCII '0'-'9' so a numeric field never holds text a plain number parser
/// would silently truncate.
enum class text_charset : std::uint8_t { Any, Digits };

/// What a scrolling region holds and how far into it the view sits; one value
/// so a region's content height and its offset can never be swapped.
struct scroll_view {
    float content_height = 0.0F;
    float offset = 0.0F;
};

/// The size a floating panel asks for; zero width or height fills the frame
/// instead. `margin` keeps every edge clear of the frame border.
struct panel_request {
    float width = 0.0F;
    float height = 0.0F;
    float margin = 0.0F;
};

/// Who may take the wheel and the pan for a scrollable surface: a dropdown
/// panel paints above the screen, so only the pointer inside its own box
/// scrolls it, while a region also refuses the wheel an open popup or a focused
/// text area above it already owns.
enum class scroll_scope : std::uint8_t { Region, Popup };

/// The opacity a modal paints itself with, clamped to the visible range, so the
/// backdrop and every widget of the dialog fade together.
[[nodiscard]] float modal_alpha(float opacity);

namespace widget_detail {
inline constexpr float hover_speed = 8.0F;
inline constexpr float press_speed = 14.0F;
inline constexpr float enable_speed = 6.5F;

/// How fast the painted offset chases the wheel target, and how close it has to
/// get before it snaps instead of easing a remaining sliver forever.
inline constexpr float scroll_rate = 22.0F;

inline constexpr float scroll_snap = 0.05F;

/// How far each eased control state has reached, all in [0, 1].
struct state_shares {
    float hover = 0.0F;
    float select = 0.0F;
    float press = 0.0F;
};

/// The three opaque text steps a control climbs: at rest, hovered, and the top
/// step it wears while selected or checked.
struct text_steps {
    color rest;
    color hover;
    color lit;
};

/// The four opaque faces a control blends between: at rest, hovered, while
/// selected or checked, and the step it lands on while held.
struct face_steps {
    color rest;
    color hover;
    color lit;
    color press;
};

/// How far a scrollbar's surface is scrolled to and how faint the bar paints.
struct scrollbar_view {
    float offset = 0.0F;
    float alpha = 1.0F;
};

/// The byte range a selection covers, low end first; a field paints, cuts and
/// reports a selection through the same range, so the two carets are folded in
/// exactly one place.
struct text_selection {
    std::size_t begin = 0;
    std::size_t end = 0;
};

/// The caret fade and the selection flag a text field paints with; both editors
/// feed the shared blink the same signals, so the two never drift apart.
struct caret_paint {
    bool selecting = false;
    float blink = 0.0F;
};

/// The editing shortcut a key press asks for; the single-line field and the
/// multi-line area read the same keys, so Ctrl+A/C/X/V behave alike in both.
enum class edit_command : std::uint8_t {
    None,
    SelectAll,
    Copy,
    Cut,
    Paste,
    Undo,
    Redo,
};

/// Blends a text ladder: selection owns the top step, so it outranks hover
/// instead of adding to it, and a press sinks the result one step down the
/// ladder. A text control has no darker pressed step of its own, and mixing the
/// press share twice in opposite directions is what once made a tab show no
/// press at all.
[[nodiscard]] color text_color(const text_steps &steps,
                               const state_shares &shares);

/// Blends a filled control's faces and mixes the pressed step last, so a press
/// still reads on a control that is already hovered or selected.
[[nodiscard]] color face_color(const face_steps &steps,
                               const state_shares &shares);

/// Fades one idle color into its hover and pressed steps, for a control with no
/// selected step of its own to climb to.
[[nodiscard]] color with_state(const color &base, const color &hover,
                               const color &press, float hover_amount,
                               float press_amount);

/// The content box a text widget lays its text out in, inset by the padding
/// every editor shares, so a caller sizing a field and the widget drawing it
/// agree on where the text sits.
[[nodiscard]] rect text_content_box(const rect &box);

/// @return Selection range of the two carets, in either order.
[[nodiscard]] text_selection selection_span(std::size_t caret,
                                            std::size_t anchor);

/// Drops the carriage return a platform clipboard or input method puts before
/// every newline, because a wrapped row only knows '\n' and would paint the
/// carriage return as an unknown glyph.
/// @throws std::bad_alloc when a container grows.
[[nodiscard]] std::string strip_carriage_returns(std::string_view text);

/// The command `key` names, or None when Ctrl is not held or the key names no
/// command, so the same key still types normally.
[[nodiscard]] edit_command edit_command_of(const key_event &key);

/// The layout-engine sizes of a floating panel and a dropdown panel; pure
/// geometry so a caller can hit-test the same box the widget paints.
[[nodiscard]] rect panel_box(const rect &viewport,
                             const panel_request &request);

[[nodiscard]] rect dropdown_panel_rect(const rect &viewport, float shown,
                                       const rect &value_box,
                                       std::size_t option_count);

[[nodiscard]] rect dropdown_panel_box(const rect &viewport,
                                      const rect &value_box,
                                      std::size_t option_count,
                                      float reveal = 1.0F);
} // namespace widget_detail
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_WIDGET_COMMON_H
