#ifndef MANOTETE_ENGINE_UI_WIDGET_COMMON_H
#define MANOTETE_ENGINE_UI_WIDGET_COMMON_H

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/types.h"

namespace manotete::engine::ui {
/// The distance one wheel notch scrolls a region, shared by every scrolling
/// surface.
inline constexpr float wheel_step = 56.0F;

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

/// Blends a text ladder: selection owns the top step, so it outranks hover
/// instead of adding to it, and a press sinks the result one step down the
/// ladder. A text control has no darker pressed step of its own, and mixing the
/// press share twice in opposite directions is what once made a tab show no
/// press at all.
color text_color(const text_steps &steps, const state_shares &shares);

/// Blends a filled control's faces and mixes the pressed step last, so a press
/// still reads on a control that is already hovered or selected.
color face_color(const face_steps &steps, const state_shares &shares);

/// Fades one idle color into its hover and pressed steps, for a control with no
/// selected step of its own to climb to.
color with_state(const color &base, const color &hover, const color &press,
                 float hover_amount, float press_amount);

/// Blends a widget's idle look into its selected or checked look by driving the
/// widget's own glide slot and returning the eased share; a tab label, a list
/// row or a checkbox mixes through it, so no selection ever switches hard.
float approach_select(frame_state &frame, widget_state &state, bool selected,
                      float speed = hover_speed);

/// Eases a control's hover share toward whether the pointer is over it, at the
/// shared hover speed, so every hoverable surface glides alike.
void approach_hover(frame_state &frame, widget_state &state, bool hot);

/// Eases the hover and drag shares a scrollbar thumb paints its color with, so
/// the thumb glides between its idle, hover and grabbed tints.
void approach_bar(frame_state &frame, widget_state &state, bool hot,
                  bool dragging);

/// Where a scrollbar's surface is scrolled to and how faint the bar paints.
struct scrollbar_view {
    float offset = 0.0F;
    float alpha = 1.0F;
};

/// Whether the pointer sits in a scrollbar's hit band of a surface that takes
/// input this frame; a disabled editor keeps its bar inert while still painting
/// it.
bool scrollbar_hot(const frame_state &frame, const scroll_metrics &metrics,
                   bool enabled = true);

/// Paints a surface's scrollbar through the one shared path: it eases the
/// thumb's hover and drag tints from the surface's state and paints the track
/// and thumb, so a dropdown, a scroll region and the text area's own bar never
/// drift apart.
void draw_scrollbar(frame_state &frame, widget_state &state,
                    const scroll_metrics &metrics, const scrollbar_view &view,
                    bool enabled = true);

void draw_text(frame_state &frame, const rect &box, std::string_view text,
               const text_style &style);

void label_centered(frame_state &frame, const rect &box, std::string_view text,
                    int size, const color &tint);

/// The byte range a selection covers, low end first; a field paints, cuts and
/// reports a selection through the same range, so the two carets are folded in
/// exactly one place.
struct text_selection {
    std::size_t begin = 0;
    std::size_t end = 0;
};

/// The content box a text widget lays its text out in, inset by the padding
/// every editor shares, so a caller sizing a field and the widget drawing it
/// agree on where the text sits.
rect text_content_box(const rect &box);

/// Keeps a field's caret and anchor inside the text it now holds; a screen may
/// replace the text while the field is focused, and a later erase must not
/// trust a stale offset.
void clamp_text_offsets(std::string_view text, widget_state &state);

/// Drops the selection of a field that lost the focus, so the highlight never
/// outlives the editing session and paints over an idle field.
void drop_idle_selection(widget_state &state, bool focused);

/// The selection range of two carets in either order.
text_selection selection_span(std::size_t caret, std::size_t anchor);

/// Removes the selected bytes and folds both carets onto the cut point; reports
/// whether there was a selection at all.
bool erase_selected_text(std::string &text, std::size_t &caret,
                         std::size_t &anchor);

/// Removes the code point before the caret and folds both carets onto it;
/// reports whether there was one, so a caller reports a change only when the
/// text really shrank.
bool erase_previous_codepoint(std::string &text, widget_state &state);

/// Removes the code point after the caret and leaves both carets where they
/// are; reports whether there was one to remove.
bool erase_next_codepoint(std::string &text, std::size_t &caret);

/// Puts the selected bytes on the clipboard and reports whether there was a
/// selection to copy.
bool copy_selection(std::string_view text, std::size_t caret,
                    std::size_t anchor);

/// The clipboard's text, or nothing when the platform hands out none.
std::optional<std::string> clipboard_text();

/// Drops the carriage return a platform clipboard or input method puts before
/// every newline, because a wrapped row only knows '\n' and would paint the
/// carriage return as an unknown glyph.
std::string strip_carriage_returns(std::string_view text);

/// Selects the whole text.
void select_all(std::string_view text, widget_state &state);

/// Deletes the selection, or the code point before the caret; reports whether
/// the text changed, so every editor's Backspace shares one rule.
bool erase_backward(std::string &text, widget_state &state);

/// Deletes the selection, or the code point after the caret; reports whether
/// the text changed, so every editor's Delete shares one rule.
bool erase_forward(std::string &text, widget_state &state);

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

/// The command `key` names, or None when Ctrl is not held or the key names no
/// command, so the same key still types normally.
edit_command edit_command_of(const key_event &key);

/// Gives a text field the focus and the press it just took, leaving the caller
/// to resolve the offset the pointer landed on.
void begin_pointer_edit(frame_state &frame, widget_id id, widget_state &state);

/// True while the pointer is down, from a mouse button or from a finger. A drag
/// has to keep following the pointer for as long as it is held, while
/// `mouse_down` drops as soon as a touch pan suppresses the click the release
/// would have made, which is exactly the frames a drag needs most. A drag ends
/// on the frame this turns false, so the lift itself needs no separate signal.
bool pointer_held(const frame_state &frame);

/// True when some other widget holds this finger, so a surface lying under the
/// pointer leaves the pan to the control that grabbed it.
bool finger_taken(const frame_state &frame, widget_id id);

/// Latches a press into a selection drag once the pointer moves away from where
/// it went down; `active` keeps a disabled field from recording a drag, and
/// measuring against the pointer rather than the box keeps a plain click from
/// extending the selection.
void update_drag_latch(frame_state &frame, widget_id id, widget_state &state,
                       bool active);

/// Ends the pointer edit this field started.
void release_pointer_edit(frame_state &frame, widget_id id,
                          widget_state &state);

/// The caret fade and the selection flag a text field paints with; both editors
/// feed the shared blink the same signals, so the two never drift apart.
struct caret_paint {
    bool selecting = false;
    float blink = 0.0F;
};

caret_paint caret_paint_of(frame_state &frame, widget_state &state,
                           bool focused, bool clicked, bool typed);

/// Paints a text field's frame: the focus animation, the filled box and the
/// stroke; `enabled` selects the disabled border and `alpha` fades the field
/// with the panel around it, after the focus animation so the stroke tracks the
/// focus of this frame instead of the previous one.
void text_field_frame(frame_state &frame, const rect &box, widget_state &state,
                      bool focused, bool enabled, float alpha);

/// Publishes the focused field's box and caret, so the interface lifts the
/// caret clear of the on-screen keyboard.
void publish_text_focus(frame_state &frame, widget_id id, const rect &box,
                        const rect &caret_box);

/// Paints the caret block at its spot with the blink fade; a fully faded caret
/// draws nothing.
void draw_caret(frame_state &frame, const rect &caret_box, float blink,
                float alpha);
} // namespace widget_detail
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_WIDGET_COMMON_H
