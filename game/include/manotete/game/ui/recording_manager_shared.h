#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <string>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/state.h"
#include "manotete/game/recording/definition.h"
#include "manotete/game/recording/library.h"
#include "manotete/game/ui/recording_manager.h"
#include "manotete/game/ui/screen.h"

namespace manotete::game::ui {

inline constexpr float column_gap = 16.0f;
inline constexpr float list_share = 0.38f;
inline constexpr float panel_padding = 16.0f;
inline constexpr float header_gap = 16.0f;
inline constexpr float list_row_height = 56.0f;
inline constexpr float list_row_gap = 6.0f;
inline constexpr float row_text_padding = 12.0f;
inline constexpr float row_first_line = 24.0f;
inline constexpr float row_second_line = 20.0f;
inline constexpr float actions_gap = 12.0f;
inline constexpr float action_gap = 8.0f;
inline constexpr float thumbnail_size = 260.0f;
inline constexpr float thumbnail_gap = 18.0f;
inline constexpr float recovered_height = 22.0f;
inline constexpr float dialog_width = 460.0f;
inline constexpr float dialog_footer_gap = 16.0f;

struct column_boxes {
    engine::ui::rect left_panel;
    engine::ui::rect left_content;
    engine::ui::rect list;
    float actions_top = 0.0f;
    engine::ui::rect right_panel;
    engine::ui::rect right_content;
};

inline column_boxes column_layout(const engine::ui::frame_state &frame) {
    const engine::ui::rect area = page_area(frame);

    const float top = area.y + header_height + header_gap;
    const float height = area.h - header_height - header_gap;
    const float left_width = area.w * list_share;

    const engine::ui::rect left_panel{area.x, top, left_width, height};

    const engine::ui::rect right_panel{left_panel.right() + column_gap, top,
                                       area.w - left_width - column_gap,
                                       height};

    const engine::ui::rect left_content = left_panel.inset(panel_padding);

    return {left_panel,
            left_content,

            {left_content.x, left_content.y, left_content.w,
             left_content.h - engine::ui::row_height - actions_gap},

            left_content.bottom() - engine::ui::row_height,

            right_panel,
            right_panel.inset(panel_padding)};
}

inline void clamp_selection(core::state &game, recording_manager_state &state) {
    const std::size_t count = game.recordings->entries().size();

    if (count == 0) {
        state.selected = 0;

        return;
    }

    if (state.selected >= count) {
        state.selected = count - 1;
    }
}

inline void reset_scroll(engine::ui::frame_state &frame,
                         recording_manager_state &state) {
    engine::ui::widget_state &scroll =
        frame.state(engine::ui::widget_key("recording-list"));

    scroll.scroll = 0.0f;
    scroll.scroll_shown = 0.0f;
    state.list_scroll = 0.0f;
}

inline void reveal_selection(engine::ui::frame_state &frame,
                             recording_manager_state &state,
                             const engine::ui::rect &viewport,
                             float content_height) {
    const float maximum = std::max(0.0f, content_height - viewport.h);
    const float step = list_row_height + list_row_gap;
    const float top = static_cast<float>(state.selected) * step;
    const float bottom = top + list_row_height;

    if (top < state.list_scroll) {
        state.list_scroll = top;
    } else if (bottom > state.list_scroll + viewport.h) {
        state.list_scroll = bottom - viewport.h;
    }

    state.list_scroll = std::clamp(state.list_scroll, 0.0f, maximum);

    engine::ui::widget_state &scroll =
        frame.state(engine::ui::widget_key("recording-list"));

    scroll.scroll = state.list_scroll;
    scroll.scroll_shown = state.list_scroll;
}

inline std::string wall_clock(std::int64_t epoch_ms) {
    const std::time_t seconds = static_cast<std::time_t>(epoch_ms / 1000);
    std::tm broken{};

#ifdef _WIN32
    localtime_s(&broken, &seconds);
#else
    localtime_r(&seconds, &broken);
#endif

    char text[64] = {};

    std::snprintf(text, sizeof(text), "%04d-%02d-%02d %02d:%02d",
                  broken.tm_year + 1900, broken.tm_mon + 1, broken.tm_mday,
                  broken.tm_hour, broken.tm_min);

    return text;
}

inline std::string thumbnail_path(const recording::recording_info &entry) {
    if (entry.meta.thumbnail.empty()) {
        return {};
    }

    return recording::asset_path(entry.directory, entry.meta.thumbnail);
}

void draw_list_column(core::state &game, engine::ui::frame_state &frame,
                      recording_manager_state &state,
                      const column_boxes &boxes);

void draw_details_column(core::state &game, engine::ui::frame_state &frame,
                         recording_manager_state &state,
                         const column_boxes &boxes);

void draw_rename_dialog(core::state &game, engine::ui::frame_state &frame,
                        recording_manager_state &state);

void draw_delete_dialog(core::state &game, engine::ui::frame_state &frame,
                        recording_manager_state &state);

} // namespace manotete::game::ui
