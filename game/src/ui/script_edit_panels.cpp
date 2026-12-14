#include "manotete/game/ui/script_edit_panels.h"

#include <algorithm>
#include <optional>
#include <ranges>
#include <string>

#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/state.h"
#include "manotete/game/ui/input_block.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/script_edit_document.h"
#include "manotete/game/ui/script_voice_panel.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui::script_edit {
namespace {
constexpr float top_height = 64.0f;
constexpr float bars_top = 64.0f;
constexpr float bars_height = 112.0f;
constexpr float columns_top = 180.0f;
constexpr float columns_padding_x = 20.0f;
constexpr float columns_padding_y = 16.0f;
constexpr float chrome_speed = 5.0f;

void sync_line_text(script_state &state, data::script_line *line) {
    if (state.text_scene != state.scene_index ||
        state.text_line != state.line_index) {
        state.text_scene = state.scene_index;
        state.text_line = state.line_index;
        state.line_text = line == nullptr ? std::string() : line->text;
    }
}
} // namespace

bool close_dropdowns(script_state &state, const bool *keep) {
    bool closed = false;

    const auto close = [&closed, keep](bool &flag) {
        if (&flag != keep && flag) {
            flag = false;
            closed = true;
        }
    };

    close(state.music_open);
    close(state.tone_open);
    close(state.scene_open);
    close(state.speaker_open);

    std::ranges::for_each(std::views::join(state.actor_open), close);

    if (keep == nullptr) {
        state.dropdown_area = {};
    }

    return closed;
}

rect editor_top_bar(const frame_state &frame) {
    return {
        .x = 0.0f,
        .y = 0.0f,
        .w = static_cast<float>(frame.dp_width),
        .h = top_height,
    };
}

rect editor_bars(const frame_state &frame) {
    return {
        .x = 0.0f,
        .y = bars_top,
        .w = static_cast<float>(frame.dp_width),
        .h = bars_height,
    };
}

rect editor_stage(const frame_state &frame) {
    // A viewport shorter than the bars leaves the stage nothing to draw into:
    // a negative height would invert every rect derived from it instead of
    // simply going away.
    return {
        .x = 0.0f,
        .y = bars_top + bars_height,
        .w = static_cast<float>(frame.dp_width),
        .h = std::max(0.0f, static_cast<float>(frame.dp_height) - bars_top -
                                bars_height),
    };
}

rect editor_left_column(const frame_state &frame) {
    // Clamped like every other editor extent: a viewport narrower than the page
    // margins would hand the column an inverted rect instead of an empty one.
    const float content_width = std::max(
        0.0f, static_cast<float>(frame.dp_width) - (columns_padding_x * 2.0f));

    return {
        .x = columns_padding_x,
        .y = columns_top + columns_padding_y,
        .w = content_width * 0.30f,
        .h = std::max(0.0f, static_cast<float>(frame.dp_height) - columns_top -
                                (columns_padding_y * 2.0f)),
    };
}

rect editor_right_column(const frame_state &frame) {
    const float content_width = std::max(
        0.0f, static_cast<float>(frame.dp_width) - (columns_padding_x * 2.0f));

    const float width = content_width * 0.26f;

    return {
        .x = static_cast<float>(frame.dp_width) - columns_padding_x - width,
        .y = columns_top + columns_padding_y,
        .w = width,
        .h = std::max(0.0f, static_cast<float>(frame.dp_height) - columns_top -
                                (columns_padding_y * 2.0f)),
    };
}

void reset_column_scroll(core::state &game) {
    frame_state &frame = game.ui->frame();
    engine::ui::scroll_reset(frame, engine::ui::widget_key(left_scroll_name));
    engine::ui::scroll_reset(frame, engine::ui::widget_key(right_scroll_name));
}

void draw_script_edit_panels(core::state &game) {
    frame_state &frame = game.ui->frame();
    script_state &state = *game.script_view;

    const rect block_area = state.dropdown_area;

    state.dropdown_area = {};

    data::script_document *script = current_script(game);

    if (script == nullptr) {
        return;
    }

    sync_line_text(state, selected_line(game));

    if (state.saved_hold > 0.0f) {
        state.saved_hold -= frame.dt;
    }

    state.saved.target = state.saved_hold > 0.0f ? 1.0f : 0.0f;
    advance_fade(frame, state.saved);

    const bool modal_open =
        state.message_modal.target > 0.0f || state.delete_modal.target > 0.0f;

    const rect left_column = editor_left_column(frame);
    const rect right_column = editor_right_column(frame);

    // The strip between the operation bars and the columns counts as chrome:
    // crossing it must not hide the panels the pointer is heading toward.
    const rect chrome_bridge{
        .x = 0.0f,
        .y = 0.0f,
        .w = static_cast<float>(frame.dp_width),
        .h = left_column.y,
    };

    const bool over = chrome_bridge.contains(frame.mouse) ||
                      left_column.contains(frame.mouse) ||
                      right_column.contains(frame.mouse);

    const bool moved = frame.mouse.x != state.chrome_mouse_x ||
                       frame.mouse.y != state.chrome_mouse_y;

    state.chrome_mouse_x = frame.mouse.x;
    state.chrome_mouse_y = frame.mouse.y;

    if (!state.preview_active && (moved || frame.mouse_pressed)) {
        state.chrome_visible = over;
    }

    state.chrome.target =
        state.chrome_visible && !modal_open && !state.preview_active ? 1.0f
                                                                     : 0.0f;

    state.chrome.speed = chrome_speed;
    advance_fade(frame, state.chrome);

    if (state.chrome_was_visible && !state.chrome_visible) {
        close_dropdowns(state, nullptr);
    }

    state.chrome_was_visible = state.chrome_visible;

    const float alpha = state.chrome.current;

    if (alpha > 0.0f) {
        std::optional<input_block> guard;

        // The chrome also stops taking input while it is still fading: an
        // unfinished fade is mid-motion, and a control the pointer has not
        // settled on must not react to a click that merely crossed it.
        if (state.preview_active || alpha < 1.0f ||
            block_area.contains(frame.mouse)) {
            guard.emplace(frame);
        }

        draw_top_bar(game, frame, state, alpha);
        draw_bars(game, frame, state, alpha);
        draw_left_column(game, frame, state, alpha);
        draw_right_column(game, frame, state, alpha);
    }
}
} // namespace manotete::game::ui::script_edit
