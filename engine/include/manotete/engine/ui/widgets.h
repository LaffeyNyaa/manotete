#ifndef MANOTETE_ENGINE_UI_WIDGETS_H
#define MANOTETE_ENGINE_UI_WIDGETS_H

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"

namespace manotete::engine::ui {
/** Height of a standard control row. */
inline constexpr float row_height = 36.0F;

/** Card press feedback is slower than ordinary controls without changing their
    shared press speed. */
inline constexpr float card_press_speed = 7.0F;

/** Applies the hover and press animation of a control; reports whether it
    consumed the press started this frame. It claims the press before easing it,
    so a hold starts animating on the frame the pointer went down instead of
    losing its first frame to the claim. */
bool pressable(frame_state &frame, widget_id id, const rect &box,
               widget_state &state, bool enabled);

/** Draws a button and reports whether the player activated it this frame. */
bool button(frame_state &frame, widget_id id, const rect &box,
            std::string_view label, const button_style &style = {});

/** Draws a checkbox square in a 24x24 dp box and returns the new value;
    `opacity` fades it with the panel around it. */
bool checkbox(frame_state &frame, widget_id id, const rect &box, bool checked,
              bool enabled = true, float opacity = 1.0F);

/** Draws a slider over the given value and writes the dragged value back. */
bool slider(frame_state &frame, widget_id id, const rect &box, float &value,
            float minimum, float maximum);

/** Which characters a text field accepts from new input; `Digits` keeps only
    ASCII '0'-'9' so a numeric field never holds text a plain number parser
    would silently truncate. */
enum class text_charset : std::uint8_t { Any, Digits };

/** Replaces the selected range with `inserted` after dropping the characters
    `charset` rejects and moves the caret there, folding the anchor; the edit
    is refused, leaving the text and the selection bit for bit untouched, when
    the result would exceed `max_length` (zero is unlimited), so callers report
    a change only when this returns true. The selection is clamped to the text,
    which keeps a stale offset from throwing. */
bool text_insert(std::string &text, std::size_t &caret, std::size_t &anchor,
                 std::string_view inserted, std::size_t max_length,
                 text_charset charset);

/** Draws a single-line text field and edits the text in place; with `password`
    set it paints bullets instead of the glyphs it holds, `opacity` fades the
    field with the panel around it, and `charset` filters the characters typed
    or pasted into it while never rewriting the text it already holds. */
text_input_result text_input(frame_state &frame, widget_id id, const rect &box,
                             std::string &text, std::size_t max_length = 0,
                             bool password = false, float opacity = 1.0F,
                             text_charset charset = text_charset::Any);

/** Padding shared by the text field and the text area, so a caller can size a
    box around a known number of text lines and measure the same content box
    the widgets lay out in. */
inline constexpr float text_box_padding_x = 12.0F;

inline constexpr float text_box_padding_y = 5.0F;

/** Draws a multi-line text field that wraps the text into `box` and edits it
    in place: Enter starts a new line, and the caret, selection, click mapping,
    Home and End and up and down all follow the text engine's actual wrapped
    rows instead of only the logical lines, so the caret never leaves the text
    the renderer paints. Ctrl+Home and Ctrl+End jump to the document ends,
    Ctrl+Z and Ctrl+Y undo and redo, and a double click selects the word under
    the pointer. While focused and its text overflows, the area keeps the wheel
    and the one-finger pan over its box for itself and an enclosing scroll
    region defers both to it through `text_scroll_area`. `enabled` stops the
    area from taking focus, input and the wheel while it keeps painting the
    text and the scroll it already had, `opacity` fades the area with the panel
    around it, and the result never reports submitted because a new line is a
    character, not a submit. */
text_input_result text_area(frame_state &frame, widget_id id, const rect &box,
                            std::string &text, std::size_t max_length = 0,
                            bool enabled = true, float opacity = 1.0F);

/** Advances the shared text caret fade and blink; input or a click restarts it
    fully visible, while an active selection holds it steady. */
float caret_opacity(frame_state &frame, widget_state &state, bool focused,
                    bool selecting, bool restart);

/** Whether this frame's key events should restart the caret blink: a repeated
    key or a bare modifier press does not count as typing. */
bool caret_restart(const frame_state &frame);

/** Space left between two tabs of a strip, part of the widget's own layout so a
    screen binding it never re-derives the distance. */
inline constexpr float tab_strip_gap = 14.0F;

/** Draws a strip of underline tabs and returns the index whose press completed
    inside its own box this frame, or -1 when nothing was picked. A tab wears no
    fill and no stroke, so the strip reads as text: each tab takes its measured
    label plus padding, left aligned in `row`, and the row falls back to equal
    slices of itself only when it cannot hold the measured strip and the slices
    still leave each tab something to press on, which keeps every tab reachable
    in a narrow window instead of pushing the last one out; a row shorter than
    its own gaps has no honest layout, so the tabs keep their content widths and
    overflow rather than collapsing into boxes that answer nothing.
    A tab paints no face and no stroke, so its label carries every state: it
    climbs the shared text ladder through `widget_detail::text_color`, from
    `theme::secondary` at rest through `theme::body_text` on hover up to
    `theme::body_text_hover` for the selected tab, so `selected` sets the
    brightness instead of tinting over it and a hover can only ever climb. A
    press sinks the label one step back down that ladder, which is what lets a
    hold read on a tab that is already hovered, and every step interpolates.
    The selected tab's underline eases between labels in position and width, and
    that glide lives in `frame.state(id)`, so the whole strip shares one stable
    `id` while each tab keeps its own hover and press under it. */
int tab_strip(frame_state &frame, widget_id id, const rect &row, int selected,
              std::span<const std::string_view> labels,
              float gap = tab_strip_gap);

/** Draws the value button of a dropdown and toggles its open flag; `opacity`
    fades it with the panel around it. */
bool dropdown_button(frame_state &frame, widget_id id, const rect &box,
                     std::string_view label, bool &open, bool enabled = true,
                     float opacity = 1.0F);

/** Draws the option panel of a dropdown below its value button; `reveal` fades
    and slides the panel in from 0 (closed) to 1 (open) and `opacity` fades it
    with the chrome around it. `current` marks the option already chosen, so the
    panel tints that row like any other selected row; an unset one marks none.
    Rows glide their hover tint like every other state color; `appear` is set on
    the first frame of a visit to the panel, whose rows had no chance to cool
    down while the panel went undrawn between visits, so a leftover tint can not
    ghost onto the reopening frame.
 */
void dropdown_panel(frame_state &frame, widget_id id, const rect &value_box,
                    const std::vector<std::string> &options, float reveal,
                    float opacity = 1.0F,
                    std::optional<std::size_t> current = std::nullopt,
                    bool appear = false);

/** Tracks presses on the fully open option panel and reports the picked index,
    or -1 while nothing was picked. */
int dropdown_panel_pick(frame_state &frame, widget_id id, const rect &value_box,
                        std::size_t option_count);

/** The area the option panel of a dropdown takes; callers that block or
    dismiss it need the same box the panel is drawn in, slide included. */
rect dropdown_panel_box(const frame_state &frame, const rect &value_box,
                        std::size_t option_count, float reveal = 1.0F);

void progress_bar(frame_state &frame, const rect &box, float fraction);

/** Draws the dimmed backdrop of a modal dialog; `opacity` fades it with the
    dialog itself. */
void modal_backdrop(frame_state &frame, float opacity = 1.0F);

/** The opacity a modal paints itself with, clamped to the visible range, so the
    backdrop and every widget of the dialog fade together. */
float modal_alpha(float opacity);

/** Opens a modal for the rest of its scope: dims the frame behind it and, while
    `block_input` holds, keeps the content drawn underneath from reacting, which
    returns when the scope ends. */
class modal_scope {
  public:
    modal_scope(frame_state &frame, float opacity, bool block_input);
    ~modal_scope();

    modal_scope(const modal_scope &) = delete;
    modal_scope &operator=(const modal_scope &) = delete;
    modal_scope(modal_scope &&) = delete;
    modal_scope &operator=(modal_scope &&) = delete;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};

/** Clips the contents of a scrolling region and scrolls it with the wheel. */
float scroll_area(frame_state &frame, widget_id id, const rect &box,
                  float content_height);

/** What a scrolling region holds and how far into it the view sits; one value
    so a region's content height and its offset can never be swapped. */
struct scroll_view {
    float content_height = 0.0F;
    float offset = 0.0F;
};

/** Ends a scrolling region and draws its scroll bar; `opacity` fades the bar
    with the panel around it. */
void scroll_area_end(frame_state &frame, widget_id id, const rect &box,
                     const scroll_view &view, float opacity = 1.0F);

/** Returns a scroll region to its top: clears both the wheel target and the
    eased offset, which is also safe while its thumb is grabbed. */
void scroll_reset(frame_state &frame, widget_id id);

/** Clears a text widget's editing state so a freshly bound value never inherits
    the previous one's caret, selection or scroll position. One reset covers
   both the single-line field and the multi-line area: it folds the caret and
   selection to the start and reuses `scroll_reset` for the offset and any drag
   left hanging. The undo history is left for the area to invalidate itself when
   the buffer changes, so a rebind of an existing field cannot replay the
   previous entry. */
void text_reset(frame_state &frame, widget_id id);

/** Scrolls a region so `item` is fully visible. `view` and `content_height`
    match the `scroll_area` call that scrolls the same box, and `item` is the
   rect as drawn this frame (offset already applied), the same space
   `frame.mouse` uses. Nothing moves while the item still fits; otherwise the
   offset jumps by exactly the overlap, is clamped to `[0, maximum]`, and writes
   both the wheel target and the shown offset so there is no easing and no read
   of the previous frame. */
void scroll_reveal(frame_state &frame, widget_id id, const rect &view,
                   float content_height, const rect &item);

/** The size a floating panel asks for; zero width or height fills the safe
    viewport instead. `margin` keeps every edge clear of the viewport border. */
struct panel_request {
    float width = 0.0F;
    float height = 0.0F;
    float margin = 0.0F;
};

/** A panel box centered in the frame's safe viewport (`dp_width`/`dp_height`,
    never the raw `viewport`), each axis capped to the request or the room the
    margin leaves and floored so a tiny screen still gets a usable panel. */
rect panel_box(const frame_state &frame, const panel_request &request);
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_WIDGETS_H
