#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "mano/engine/ui/frame.h"
#include "mano/engine/ui/theme.h"
#include "mano/engine/ui/types.h"

namespace mano::engine::ui {

/** Height of a standard control row. */
inline constexpr float row_height = 36.0f;

/** Card press feedback is slower than ordinary controls without changing their
    shared press speed. */
inline constexpr float card_press_speed = 7.0f;

/** Applies the hover and press animation of a control; reports whether it
    consumed the press started this frame. */
bool pressable(frame_state &frame, widget_id id, const rect &box,
               widget_state &state, bool enabled);

/** Draws a button and reports whether the player activated it this frame. */
bool button(frame_state &frame, widget_id id, const rect &box,
            std::string_view label, const button_style &style = {});

/** Draws a checkbox square in a 24x24 dp box and returns the new value;
    `opacity` fades it with the panel around it. */
bool checkbox(frame_state &frame, widget_id id, const rect &box, bool checked,
              bool enabled = true, float opacity = 1.0f);

/** Draws a slider over the given value and writes the dragged value back. */
bool slider(frame_state &frame, widget_id id, const rect &box, float &value,
            float minimum, float maximum);

/** Which characters a text field accepts from new input; `Digits` keeps only
    ASCII '0'-'9' so a numeric field never holds text a plain number parser
    would silently truncate. */
enum class text_charset { Any, Digits };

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
                             bool password = false, float opacity = 1.0f,
                             text_charset charset = text_charset::Any);

/** Padding shared by the text field and the text area, so a caller can size a
    box around a known number of text lines and measure the same content box
    the widgets lay out in. */
inline constexpr float text_box_padding_x = 12.0f;

inline constexpr float text_box_padding_y = 5.0f;

/** The byte offset of every line's first character, so a multi-line editor can
    map between text offsets and rows without rescanning the text inside its
    layout each time; the first entry is always zero. */
std::vector<std::size_t> text_line_starts(std::string_view text);

/** The index of the line holding the byte offset `offset`; offsets past the
    text land on its last line. */
std::size_t text_line_index(const std::vector<std::size_t> &starts,
                            std::size_t offset);

/** The characters of one line, without the newline that ends it, so a line
    lays out as its own row; `line` past the text yields an empty view. */
std::string_view text_line_text(std::string_view text,
                                const std::vector<std::size_t> &starts,
                                std::size_t line);

/** The height the multi-line layout of `text` occupies inside a box `width`
    wide: every line wraps and counts at least one line box, matching what a
    text area scrolls, so a caller can tell whether the area overflows before
    drawing it. */
float text_area_height(frame_state &frame, std::string_view text, float width,
                       const text_style &style);

/** Draws a multi-line text field that wraps the text into `box` and edits it
    in place: Enter starts a new line, Home and End and Ctrl+Left and Ctrl+Right
    move inside the line, and the view follows the caret. The wheel scrolls the
    content only while the field is focused, and a caller embedding it in a
    scroll region must defer the wheel over the box to it while it holds focus
    (set `popup_wheel_area` before the region draws), or the region consumes
    the wheel first. `opacity` fades the area with the panel around it, and the
    result never reports submitted because a new line is a character, not a
    submit. The caret mapping stays approximate on wrapped segments, like the
    single-line field, because the text engine measures advance, not layout. */
text_input_result text_area(frame_state &frame, widget_id id, const rect &box,
                            std::string &text, std::size_t max_length = 0,
                            float opacity = 1.0f);

/** Advances the shared text caret fade and blink; input or a click restarts it
    fully visible, while an active selection holds it steady. */
float caret_opacity(frame_state &frame, widget_state &state, bool focused,
                    bool selecting, bool restart);

/** Draws one tab header of equal width; the selected tab gets the accent
    underline. */
bool tab(frame_state &frame, widget_id id, const rect &box,
         std::string_view label, bool selected);

/** Draws the value button of a dropdown and toggles its open flag; `opacity`
    fades it with the panel around it. */
bool dropdown_button(frame_state &frame, widget_id id, const rect &box,
                     std::string_view label, bool &open, bool enabled = true,
                     float opacity = 1.0f);

/** Draws the option panel of a dropdown below its value button; `reveal` fades
    and slides the panel in from 0 (closed) to 1 (open) and `opacity` fades it
    with the chrome around it. */
void dropdown_panel(frame_state &frame, widget_id id, const rect &value_box,
                    const std::vector<std::string> &options, int selected,
                    float reveal, float opacity = 1.0f);

/** Tracks presses on the fully open option panel and reports the picked index,
    or -1 while nothing was picked. */
int dropdown_panel_pick(frame_state &frame, widget_id id, const rect &value_box,
                        std::size_t option_count);

/** The area the option panel of a dropdown takes; callers that block or
    dismiss it need the same box the panel is drawn in, slide included. */
rect dropdown_panel_box(const frame_state &frame, const rect &value_box,
                        std::size_t option_count, float reveal = 1.0f);

/** Draws a progress bar filled to the given fraction. */
void progress_bar(frame_state &frame, const rect &box, float fraction);

/** Draws a card whose image fills it, with a name bar and a delete cross. */
struct card_style {
    gpu::texture_id image = gpu::texture_none;
    float image_aspect = 0.0f;
    std::string_view name;
    bool selected = false;
    bool disabled = false;
    bool deletable = false;
    bool plus = false;
};

struct card_result {
    bool pressed = false;
    bool deleted = false;
};

card_result card(frame_state &frame, widget_id id, const rect &box,
                 const card_style &style);

/** Draws the dimmed backdrop of a modal dialog; `opacity` fades it with the
    dialog itself. */
void modal_backdrop(frame_state &frame, float opacity = 1.0f);

/** Clips the contents of a scrolling region and scrolls it with the wheel. */
float scroll_area(frame_state &frame, widget_id id, const rect &box,
                  float content_height);

/** Ends a scrolling region and draws its scroll bar. */
void scroll_area_end(frame_state &frame, widget_id id, const rect &box,
                     float content_height, float offset, float opacity = 1.0f);

} // namespace mano::engine::ui
