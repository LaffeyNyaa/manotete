#pragma once

#include <array>
#include <cstddef>
#include <string>
#include <string_view>

#include <SDL3/SDL.h>

#include "mano/engine/gpu/renderer.h"
#include "mano/engine/ui/frame.h"
#include "mano/engine/ui/text_engine.h"
#include "mano/engine/ui/theme.h"
#include "mano/engine/ui/types.h"
#include "mano/engine/ui/widgets.h"

#include "mano/game/ui/state.h"

namespace mano::game::core {
struct state;
}

namespace mano::game::ui {

using engine::ui::frame_state;
using engine::ui::rect;
using engine::ui::widget_id;
using engine::ui::widget_key;

/** Height of the page header row and the padding around a page. */
inline constexpr float header_height = 40.0f;

inline constexpr float page_padding_x = 20.0f;
inline constexpr float page_padding_y = 18.0f;

/** Distance from the page's right edge to the right edge of a header action,
    keeping the frame rate readout of the corner clear. */
inline constexpr float header_action_margin = 96.0f;

/** The area a page draws its content into, inset by the page padding. */
rect page_area(const frame_state &frame);

/** Width a button needs to show `label` without clipping it. */
float button_width(const frame_state &frame, std::string_view label,
                   int size = 18);

/** The box of a label-sized button anchored at `at`. */
rect button_box(const frame_state &frame, engine::ui::point at,
                std::string_view label, int size = 18, float height = 36.0f,
                float padding = 12.0f);

/** Draws the page header and reports whether the back button was pressed. */
bool page_header(frame_state &frame, std::string_view title,
                 bool back_enabled = true, float alpha = 1.0f);

/** Draws one line of text with the given style; returns the height used. */
float label(frame_state &frame, const rect &box, std::string_view text,
            int size = 18,
            const engine::ui::color &tint = engine::ui::theme::body_text,
            engine::ui::text_align align = engine::ui::text_align::Left);

/** Draws the muted label of a setting row. */
void field_label(frame_state &frame, const rect &box, std::string_view text,
                 float alpha = 1.0f);

/** An uploaded asset texture together with the size of its image. */
struct image {
    engine::gpu::texture_id texture = engine::gpu::texture_none;
    int width = 0;
    int height = 0;

    /** Width over height of the image; 1 when it has not decoded yet. */
    float aspect() const;
};

/** The texture of an asset path relative to the game data root; its texture is
    empty until the worker finished decoding it. */
image load_image(core::state &game, std::string_view relative);

/** Draws an image scaled to cover `box`, clipped by it. */
void draw_image(frame_state &frame, const image &asset, const rect &box,
                const engine::ui::image_style &style = {});

/** Copies a null terminated char buffer into a string. */
std::string buffer_text(const char *data, std::size_t capacity);

/** Writes `value` into a fixed char buffer, truncating it and keeping the null
    terminator. */
void store_text(char *data, std::size_t capacity, std::string_view value);

/** Draws a text field bound to a fixed char buffer, faded with the panel
    around it by `opacity`. */
template <std::size_t N>
engine::ui::text_input_result
text_field(frame_state &frame, widget_id id, const rect &box,
           std::array<char, N> &buffer, std::size_t max_length = N - 1,
           float opacity = 1.0f) {
    std::string value = buffer_text(buffer.data(), N);

    engine::ui::text_input_result result = engine::ui::text_input(
        frame, id, box, value, max_length, false, opacity);

    if (result.changed) {
        store_text(buffer.data(), N, value);
    }

    return result;
}

/** Whether Escape or Android Back was pressed this frame. */
bool escape_pressed(const frame_state &frame);

/** Consumes Escape or Android Back for the topmost layer handling it. */
bool consume_escape(frame_state &frame);

/** Whether Return or keypad Enter was pressed this frame. */
bool enter_pressed(const frame_state &frame);

/** Advances a fade from 0 to 1 and reports whether it is still running. */
void advance_fade(frame_state &frame, fade &value);

} // namespace mano::game::ui
