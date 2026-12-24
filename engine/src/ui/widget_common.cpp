#include "manotete/engine/ui/widget_common.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <ranges>
#include <string>
#include <string_view>

#include <SDL3/SDL.h>

#include "manotete/engine/ui/theme.h"

namespace manotete::engine::ui {
float modal_alpha(float opacity) { return std::clamp(opacity, 0.0F, 1.0F); }

namespace widget_detail {
namespace {
constexpr float panel_minimum_width = 240.0F;
constexpr float panel_minimum_height = 120.0F;
constexpr float dropdown_item_height = 38.0F;

/// Rows a panel must still show below before flipping above the button is worth
/// the change of side, so a panel that comfortably fits downward never jumps.
constexpr float dropdown_flip_minimum_rows = 3.0F;
} // namespace

color text_color(const text_steps &steps, const state_shares &shares) {
    const float hovered = std::clamp(shares.hover, 0.0F, 1.0F);
    const float selected = std::clamp(shares.select, 0.0F, 1.0F);
    const float held = std::clamp(shares.press, 0.0F, 1.0F);

    const float level = std::max(hovered, selected * 2.0F);

    const auto step = [steps](float reached) {
        return reached <= 1.0F ? mix(steps.rest, steps.hover, reached)
                               : mix(steps.hover, steps.lit, reached - 1.0F);
    };

    return mix(step(level), step(std::max(level - 1.0F, 0.0F)), held);
}

color face_color(const face_steps &steps, const state_shares &shares) {
    const float hovered = std::clamp(shares.hover, 0.0F, 1.0F);
    const float selected = std::clamp(shares.select, 0.0F, 1.0F);
    const float held = std::clamp(shares.press, 0.0F, 1.0F);

    const color raised =
        mix(mix(steps.rest, steps.hover, hovered), steps.lit, selected);

    return mix(raised, steps.press, held);
}

color with_state(const color &base, const color &hover, const color &press,
                 float hover_amount, float press_amount) {
    const face_steps steps{
        .rest = base,
        .hover = hover,
        .lit = base,
        .press = press,
    };

    return face_color(steps, {.hover = hover_amount, .press = press_amount});
}

rect text_content_box(const rect &box) {
    return box.inset({
        .left = text_box_padding_x,
        .top = text_box_padding_y,
        .right = text_box_padding_x,
        .bottom = text_box_padding_y,
    });
}

text_selection selection_span(std::size_t caret, std::size_t anchor) {
    return {.begin = std::min(caret, anchor), .end = std::max(caret, anchor)};
}

std::string strip_carriage_returns(std::string_view text) {
    std::string stripped;
    stripped.reserve(text.size());

    std::ranges::copy_if(text, std::back_inserter(stripped),
                         [](char value) { return value != '\r'; });

    return stripped;
}

edit_command edit_command_of(const key_event &key) {
    if ((key.modifiers & SDL_KMOD_CTRL) == 0) {
        return edit_command::None;
    }

    switch (key.keycode) {
    case SDLK_A:
        return edit_command::SelectAll;
    case SDLK_C:
        return edit_command::Copy;
    case SDLK_X:
        return edit_command::Cut;
    case SDLK_V:
        return edit_command::Paste;
    case SDLK_Z:
        return edit_command::Undo;
    case SDLK_Y:
        return edit_command::Redo;
    default:
        return edit_command::None;
    }
}

rect panel_box(const rect &viewport, const panel_request &request) {
    const float margin = std::max(0.0F, request.margin);

    const float room_w = std::max(0.0F, viewport.w - (margin * 2.0F));
    const float room_h = std::max(0.0F, viewport.h - (margin * 2.0F));

    // A panel asks for a size; zero fills the room the margin leaves. Either
    // way it stays inside that room but keeps a floor, so an unusually narrow
    // or short viewport can never collapse it to a sliver.
    const float floor_w = std::min(panel_minimum_width, room_w);
    const float floor_h = std::min(panel_minimum_height, room_h);

    const float wanted_w =
        request.width > 0.0F ? std::min(request.width, room_w) : room_w;

    const float wanted_h =
        request.height > 0.0F ? std::min(request.height, room_h) : room_h;

    const float width = std::max(wanted_w, floor_w);
    const float height = std::max(wanted_h, floor_h);

    const float x = margin + ((room_w - width) * 0.5F);
    const float y = margin + ((room_h - height) * 0.5F);

    return {.x = x, .y = y, .w = width, .h = height};
}

rect dropdown_panel_rect(const rect &viewport, float shown,
                         const rect &value_box, std::size_t option_count) {
    const float desired = std::min(
        320.0F,
        (static_cast<float>(option_count) * dropdown_item_height) + 2.0F);

    const float slide = (1.0F - shown) * 6.0F;

    // The panel stays inside the frame's own height, so its last option never
    // lands outside the window.
    const float below_top = value_box.y + 40.0F + slide;

    const float below_room = std::max(0.0F, viewport.h - below_top - 8.0F);

    const float above_room = std::max(0.0F, value_box.y - 8.0F);

    // A button near the bottom of a short screen has barely any room below, so
    // the panel opens upward with its bottom resting on the button top, capped
    // to whatever space that side really has. It only flips when below cannot
    // show a few rows and above shows strictly more.
    if (below_room < std::min(desired, dropdown_item_height *
                                           dropdown_flip_minimum_rows) &&
        above_room > below_room) {
        const float height = std::min(desired, above_room);

        return {
            .x = value_box.x,
            .y = value_box.y - height - 2.0F + slide,
            .w = value_box.w,
            .h = height,
        };
    }

    return {
        .x = value_box.x,
        .y = below_top,
        .w = value_box.w,
        .h = std::min(desired, below_room),
    };
}

rect dropdown_panel_box(const rect &viewport, const rect &value_box,
                        std::size_t option_count, float reveal) {
    return dropdown_panel_rect(viewport, std::clamp(reveal, 0.0F, 1.0F),
                               value_box, option_count);
}
} // namespace widget_detail
} // namespace manotete::engine::ui
