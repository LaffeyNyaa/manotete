#ifndef MANOTETE_GAME_UI_SCREEN_H
#define MANOTETE_GAME_UI_SCREEN_H

#include <array>
#include <cstddef>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>

#include <SDL3/SDL.h>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::core {
struct state;
}

namespace manotete::game::ui {
using engine::ui::frame_state;
using engine::ui::rect;
using engine::ui::widget_id;
using engine::ui::widget_key;

inline constexpr float header_height = 40.0F;

inline constexpr float page_padding_x = 20.0F;
inline constexpr float page_padding_y = 18.0F;

/** Distance from the page's right edge to the right edge of a header action,
    keeping the frame rate readout of the corner clear. */
inline constexpr float header_action_margin = 96.0F;

rect page_area(const frame_state &frame);

/** The page area below the header row, with `gap` between the two. */
rect page_body(const frame_state &frame, float gap);

/** The fixed areas of a page panel: the panel fill, the stroke inset a
    scrolling region inside it draws in, and the padding inset the content
    lays out in. */
struct page_boxes {
    rect panel;
    rect scroll;
    rect content;
};

/** Lays out the page body as one inset panel. The gap below the header and the
    content padding travel as a struct, so the two distances cannot trade
    places at a call site. */
struct page_insets {
    float gap = 0.0F;
    float padding = 0.0F;
};

page_boxes page_panel_boxes(const frame_state &frame,
                            const page_insets &insets);

/** Draws a page panel's fill and border, shared by every list and edit page. */
void page_panel(frame_state &frame, const rect &box);

/** The box of a right-aligned header action of `width`, kept clear of the frame
    rate readout in the corner. */
rect header_action_box(const frame_state &frame, float width);

/** The font size, box height and text padding of a button. Bundled because the
    three numbers are all plain scalars that a positional call could hand over
    in the wrong slots; height is ignored when only a width is measured. */
struct button_metrics {
    int size = engine::ui::theme::body_size;
    float padding = 12.0F;
    float height = 36.0F;
};

/** The width a button needs for `label`, with the metrics' padding between the
    text and the border on each side; the script editor passes its narrower
    padding. */
float button_width(const frame_state &frame, std::string_view label,
                   const button_metrics &metrics = {});

rect button_box(const frame_state &frame, engine::ui::point at,
                std::string_view label, const button_metrics &metrics = {});

/** Draws a right-aligned header action and reports whether it was pressed. */
bool draw_header_action(frame_state &frame, widget_id id,
                        std::string_view label);

/** Returns whether the back button was pressed; Escape goes through the same
    path once the screen below has not consumed it. */
bool page_header(frame_state &frame, std::string_view title,
                 bool back_enabled = true, float alpha = 1.0F);

/** Draws one line of text and returns the height it used. */
float label(frame_state &frame, const rect &box, std::string_view text,
            int size = engine::ui::theme::body_size,
            const engine::ui::color &tint = engine::ui::theme::body_text,
            engine::ui::text_align align = engine::ui::text_align::Left);

/** Draws one line of text shortened to `box`'s width, so a message longer than
    its row ends in an ellipsis instead of painting over the next control. */
float label_elided(frame_state &frame, const rect &box, std::string_view text,
                   int size = engine::ui::theme::body_size,
                   const engine::ui::color &tint = engine::ui::theme::body_text,
                   engine::ui::text_align align = engine::ui::text_align::Left);

/** The toolkit centres a 16dp caption 2dp above the reference layout's block
    field row, so block rows nudge the caption box down while flex rows do
    not. */
inline constexpr float field_caption_shift = 2.0F;

void field_label(frame_state &frame, const rect &box, std::string_view text,
                 float alpha = 1.0F, float shift = 0.0F);

/** An uploaded asset texture together with the size of its image. */
struct image {
    engine::gpu::texture_id texture = engine::gpu::texture_none;
    int width = 0;
    int height = 0;

    /** Width over height of the image; 1 when it has not decoded yet. */
    [[nodiscard]] float aspect() const;
};

/** The texture of an asset path relative to the game data root; its texture is
    empty until the worker finished decoding it. */
image load_image(core::state &game, std::string_view relative);

/** Draws an image scaled to cover `box`, clipped by it. */
void draw_image(frame_state &frame, const image &asset, const rect &box,
                const engine::ui::image_style &style = {});

/** The text of a fixed char buffer up to its null terminator. The span is the
    bounded read of a widget's own storage, so a caller can never pair a pointer
    with a capacity that buffer does not have. */
std::string buffer_text(std::span<const char> buffer);

/** Writes `value` into a fixed char buffer, truncating it and keeping the null
    terminator. */
void store_text(std::span<char> buffer, std::string_view value);

/** Writes `format`-formatted text into a fixed char buffer, clearing it when
    the conversion fails so a field never keeps the previous frame's value. */
template <typename... Args>
void store_formatted(std::span<char> buffer, std::string_view format,
                     Args... args) {
    try {
        store_text(buffer,
                   std::vformat(format, std::make_format_args(args...)));
    } catch (const std::format_error &) {
        if (!buffer.empty()) {
            buffer.front() = '\0';
        }
    }
}

/** The editable text of the fixed-length buffer of field `id`, held in `texts`
    so drawing a field never rebuilds its string; the buffer stays
   authoritative, so a value arriving from the network reaches the field on the
   next frame it draws. The map belongs to the game state, never to a static,
   because every test and screen instance shares one process. */
std::string &field_text(std::unordered_map<widget_id, std::string> &texts,
                        widget_id id, std::span<const char> buffer);

template <std::size_t N>
engine::ui::text_input_result
text_field(frame_state &frame, widget_id id, const rect &box,
           std::unordered_map<widget_id, std::string> &texts,
           std::array<char, N> &buffer, std::size_t max_length = N - 1,
           float opacity = 1.0F,
           engine::ui::text_charset charset = engine::ui::text_charset::Any) {
    std::string &value = field_text(texts, id, buffer);

    engine::ui::text_input_result result = engine::ui::text_input(
        frame, id, box, value, max_length, false, opacity, charset);

    if (result.changed) {
        store_text(buffer, value);
    }

    return result;
}

/** Whether Escape or Android Back was pressed this frame. */
bool escape_pressed(const frame_state &frame);

/** Consumes Escape or Android Back for the topmost layer handling it. */
bool consume_escape(frame_state &frame);

bool enter_pressed(const frame_state &frame);

void advance_fade(frame_state &frame, fade &value);
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_SCREEN_H
