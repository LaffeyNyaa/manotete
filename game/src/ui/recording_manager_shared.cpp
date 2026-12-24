#include "manotete/game/ui/recording_manager_shared.h"

#include <cstddef>
#include <cstdint>
#include <ctime>
#include <format>
#include <functional>
#include <string>
#include <unordered_map>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/recording/definition.h"
#include "manotete/game/recording/library.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/screen.h"

namespace manotete::game::ui {
namespace {
std::string format_wall_clock(std::int64_t epoch_ms) {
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

/// The list rows and the detail panel repeat the same handful of stamps every
/// frame, so a finished string waits behind the instant it describes.
struct wall_clocks {
    static wall_clocks &instance() {
        static wall_clocks clocks;
        return clocks;
    }

    std::string text(std::int64_t epoch_ms) {
        const auto found = entries.find(epoch_ms);

        if (found != entries.end()) {
            return found->second;
        }

        const std::string stamp = format_wall_clock(epoch_ms);

        if (entries.size() >= memo_limit) {
            entries.clear();
        }

        entries.emplace(epoch_ms, stamp);

        return stamp;
    }

    static constexpr std::size_t memo_limit = 1024;

    std::unordered_map<std::int64_t, std::string> entries;
};
} // namespace

column_boxes column_layout(const engine::ui::frame &frame) {
    const engine::ui::rect area = page_area(frame);

    const float top = area.y + header_height + header_gap;
    const float height = area.h - header_height - header_gap;
    const float left_width = area.w * list_share;

    const engine::ui::rect left_panel{
        .x = area.x,
        .y = top,
        .w = left_width,
        .h = height,
    };

    const engine::ui::rect right_panel{
        .x = left_panel.right() + column_gap,
        .y = top,
        .w = area.w - left_width - column_gap,
        .h = height,
    };

    const engine::ui::rect left_content = left_panel.inset(panel_padding);

    return {
        .left_panel = left_panel,
        .left_content = left_content,

        .list =
            {
                .x = left_content.x,
                .y = left_content.y,
                .w = left_content.w,
                .h = left_content.h - engine::ui::row_height - actions_gap,
            },
        .actions_top = left_content.bottom() - engine::ui::row_height,

        .right_panel = right_panel,
        .right_content = right_panel.inset(panel_padding),
    };
}

void ui::lobby_host::clamp_selection(recording_manager_state &state) const {
    core::game &game = owner();
    const std::size_t count = game.recordings().library()->entries().size();

    if (count == 0) {
        state.selected = 0;
        return;
    }

    if (state.selected >= count) {
        state.selected = count - 1;
    }
}

void recording_manager_shared_helpers::reset_scroll(
    engine::ui::frame &frame, recording_manager_state &state) {
    frame.scrolling().scroll_reset(engine::ui::widget_key("recording-list"));
    state.list_scroll = 0.0F;
}

void recording_manager_shared_helpers::reveal_selection(
    engine::ui::frame &frame, recording_manager_state &state,
    const engine::ui::rect &viewport, float content_height) {
    const float step = list_row_height + list_row_gap;

    // The helper expects the row in drawing coordinates, i.e. with the offset
    // this frame drew it at, so the reveal only moves a row that actually left
    // the viewport instead of fighting the bar's own clamp.
    const engine::ui::rect item{
        .x = viewport.x,
        .y = viewport.y - state.list_scroll +
             (static_cast<float>(state.selected) * step),
        .w = viewport.w,
        .h = list_row_height,
    };

    frame.scrolling().scroll_reveal(engine::ui::widget_key("recording-list"),
                                    viewport, content_height, item);
}

std::string wall_clock(std::int64_t epoch_ms) {
    return wall_clocks::instance().text(epoch_ms);
}

std::string thumbnail_path(const recording::recording_info &entry) {
    if (entry.meta.thumbnail.empty()) {
        return {};
    }

    return recording::definition::asset_path(entry.directory,
                                             entry.meta.thumbnail);
}
} // namespace manotete::game::ui
