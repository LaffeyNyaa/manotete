#pragma once

#include <cstddef>
#include <string_view>

#include "mano/engine/ui/frame.h"
#include "mano/engine/ui/text_engine.h"
#include "mano/engine/ui/theme.h"
#include "mano/engine/ui/types.h"

namespace mano::engine::ui {

namespace widget_detail {

inline constexpr float hover_speed = 8.0f;
inline constexpr float press_speed = 14.0f;
inline constexpr float wheel_step = 56.0f;
inline constexpr float scrollbar_width = 10.0f;
inline constexpr float scrollbar_bar = 4.0f;
inline constexpr float scrollbar_minimum = 24.0f;
inline constexpr float delete_size = 26.0f;
inline constexpr float delete_margin = 6.0f;

inline color with_state(const color &base, const color &hover,
                        const color &press, float hover_amount,
                        float press_amount) {
    return mix(mix(base, hover, hover_amount), press, press_amount);
}

inline text_style make_style(int size, const color &tint, text_align align) {
    text_style style;
    style.size = size;
    style.tint = tint;
    style.align = align;

    return style;
}

inline void draw_text(frame_state &frame, const rect &box,
                      std::string_view text, const text_style &style) {
    frame.text->draw(*frame.draw, text, box, style);
}

inline void label_centered(frame_state &frame, const rect &box,
                           std::string_view text, int size, const color &tint) {
    text_style style = make_style(size, tint, text_align::Center);
    style.line_height = box.h;
    draw_text(frame, box, text, style);
}

} // namespace widget_detail

} // namespace mano::engine::ui
