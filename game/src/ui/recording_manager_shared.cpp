#include "manotete/game/ui/recording_manager_shared.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <ctime>
#include <format>
#include <string>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/recording/definition.h"
#include "manotete/game/recording/library.h"
#include "manotete/game/ui/screen.h"

namespace manotete::game::ui {
column_boxes column_layout(const engine::ui::frame_state &frame) {
    const engine::ui::rect area = page_area(frame);

    const float top = area.y + header_height + header_gap;
    const float height = area.h - header_height - header_gap;
    const float left_width = area.w * list_share;

    const engine::ui::rect left_panel{
        .x = area.x, .y = top, .w = left_width, .h = height};

    const engine::ui::rect right_panel{.x = left_panel.right() + column_gap,
                                       .y = top,
                                       .w = area.w - left_width - column_gap,
                                       .h = height};

    const engine::ui::rect left_content = left_panel.inset(panel_padding);

    return {
        .left_panel = left_panel,
        .left_content = left_content,

        .list = {.x = left_content.x,
                 .y = left_content.y,
                 .w = left_content.w,
                 .h = left_content.h - engine::ui::row_height - actions_gap},

        .actions_top = left_content.bottom() - engine::ui::row_height,

        .right_panel = right_panel,
        .right_content = right_panel.inset(panel_padding)};
}

void clamp_selection(core::state &game, recording_manager_state &state) {
    const std::size_t count = game.recordings->entries().size();

    if (count == 0) {
        state.selected = 0;
        return;
    }

    if (state.selected >= count) {
        state.selected = count - 1;
    }
}

void reset_scroll(engine::ui::frame_state &frame,
                  recording_manager_state &state) {
    engine::ui::widget_state &scroll =
        frame.state(engine::ui::widget_key("recording-list"));

    scroll.scroll = 0.0f;
    scroll.scroll_shown = 0.0f;
    state.list_scroll = 0.0f;
}

void reveal_selection(engine::ui::frame_state &frame,
                      recording_manager_state &state,
                      const engine::ui::rect &viewport, float content_height) {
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

std::string wall_clock(std::int64_t epoch_ms) {
    const auto seconds = static_cast<std::time_t>(epoch_ms / 1000);
    std::tm broken{};

#ifdef _WIN32
    if (localtime_s(&broken, &seconds) != 0) {
        (void)gmtime_s(&broken, &seconds);
    }
#else
    if (localtime_r(&seconds, &broken) == nullptr) {
        gmtime_r(&seconds, &broken);
    }
#endif

    return std::format("{:04}-{:02}-{:02} {:02}:{:02}", broken.tm_year + 1900,
                       broken.tm_mon + 1, broken.tm_mday, broken.tm_hour,
                       broken.tm_min);
}

std::string thumbnail_path(const recording::recording_info &entry) {
    if (entry.meta.thumbnail.empty()) {
        return {};
    }

    return recording::asset_path(entry.directory, entry.meta.thumbnail);
}
} // namespace manotete::game::ui
