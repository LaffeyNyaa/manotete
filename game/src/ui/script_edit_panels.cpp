#include "manotete/game/ui/script_edit_panels.h"

#include <algorithm>
#include <optional>
#include <ranges>
#include <string>

#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/input_block.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/script_edit_document.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/script_voice_panel.h"
#include "manotete/game/ui/script_work_host.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui::script_edit {
namespace {
constexpr float top_height = 64.0F;
constexpr float bars_top = 64.0F;
constexpr float bars_height = 112.0F;
constexpr float columns_top = 180.0F;
constexpr float columns_padding_x = 20.0F;
constexpr float columns_padding_y = 16.0F;
constexpr float chrome_speed = 5.0F;

/// Frame-drawing and state-mutating helpers for the script edit panels module.
struct script_edit_panels_local {
    static void sync_line_text(script_state &state, data::script_line *line);
};

void script_edit_panels_local::sync_line_text(script_state &state,
                                              data::script_line *line) {
    if (state.text_scene != state.scene_index ||
        state.text_line != state.line_index) {
        state.text_scene = state.scene_index;
        state.text_line = state.line_index;
        state.line_text = line == nullptr ? std::string() : line->text;
    }
}
} // namespace

bool script_edit_panels_helpers::close_dropdowns(script_state &state,
                                                 const bool *keep) {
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

rect editor_top_bar(const frame &frame) {
    return {
        .x = 0.0F,
        .y = 0.0F,
        .w = static_cast<float>(frame.metrics().dp_width()),
        .h = top_height,
    };
}

rect editor_bars(const frame &frame) {
    return {
        .x = 0.0F,
        .y = bars_top,
        .w = static_cast<float>(frame.metrics().dp_width()),
        .h = bars_height,
    };
}

rect editor_stage(const frame &frame) {
    // A viewport shorter than the bars leaves the stage nothing to draw into:
    // a negative height would invert every rect derived from it instead of
    // simply going away.
    return {
        .x = 0.0F,
        .y = bars_top + bars_height,
        .w = static_cast<float>(frame.metrics().dp_width()),
        .h = std::max(0.0F, static_cast<float>(frame.metrics().dp_height()) -
                                bars_top - bars_height),
    };
}

rect editor_left_column(const frame &frame) {
    // Clamped like every other editor extent: a viewport narrower than the page
    // margins would hand the column an inverted rect instead of an empty one.
    const float content_width =
        std::max(0.0F, static_cast<float>(frame.metrics().dp_width()) -
                           (columns_padding_x * 2.0F));

    return {
        .x = columns_padding_x,
        .y = columns_top + columns_padding_y,
        .w = content_width * 0.30F,
        .h = std::max(0.0F, static_cast<float>(frame.metrics().dp_height()) -
                                columns_top - (columns_padding_y * 2.0F)),
    };
}

rect editor_right_column(const frame &frame) {
    const float content_width =
        std::max(0.0F, static_cast<float>(frame.metrics().dp_width()) -
                           (columns_padding_x * 2.0F));

    const float width = content_width * 0.26F;

    return {
        .x = static_cast<float>(frame.metrics().dp_width()) -
             columns_padding_x - width,
        .y = columns_top + columns_padding_y,
        .w = width,
        .h = std::max(0.0F, static_cast<float>(frame.metrics().dp_height()) -
                                columns_top - (columns_padding_y * 2.0F)),
    };
}
} // namespace manotete::game::ui::script_edit

namespace manotete::game::ui {
void ui::script_editor_host::reset_column_scroll() const {
    core::game &game = owner();
    using namespace manotete::game::ui::script_edit;
    frame &frame = game.ui()->frame();
    frame.scrolling().scroll_reset(engine::ui::widget_key(left_scroll_name));
    frame.scrolling().scroll_reset(engine::ui::widget_key(right_scroll_name));
}
} // namespace manotete::game::ui

namespace manotete::game::ui::script_edit {

} // namespace manotete::game::ui::script_edit

namespace manotete::game::ui {
void ui::script_editor_host::draw_script_edit_panels() const {
    core::game &game = owner();
    using namespace manotete::game::ui::script_edit;
    frame &frame = game.ui()->frame();
    script_state &state = *game.script_view();

    const rect block_area = state.dropdown_area;

    state.dropdown_area = {};

    data::script_document *script = game.script_ui().current_script();

    if (script == nullptr) {
        return;
    }

    script_edit_panels_local::sync_line_text(state,
                                             game.script_ui().selected_line());

    if (state.saved_hold > 0.0F) {
        state.saved_hold -= frame.metrics().dt();
    }

    state.saved.sync(state.saved_hold > 0.0F);
    screen_helpers::advance_fade(frame, state.saved);

    const bool modal_open =
        state.message_modal.target > 0.0F || state.delete_modal.target > 0.0F;

    const rect left_column = editor_left_column(frame);
    const rect right_column = editor_right_column(frame);

    // The strip between the operation bars and the columns counts as chrome:
    // crossing it must not hide the panels the pointer is heading toward.
    const rect chrome_bridge{
        .x = 0.0F,
        .y = 0.0F,
        .w = static_cast<float>(frame.metrics().dp_width()),
        .h = left_column.y,
    };

    const bool over = chrome_bridge.contains(frame.pointer().mouse()) ||
                      left_column.contains(frame.pointer().mouse()) ||
                      right_column.contains(frame.pointer().mouse());

    const bool moved = frame.pointer().mouse().x != state.chrome_mouse_x ||
                       frame.pointer().mouse().y != state.chrome_mouse_y;

    state.chrome_mouse_x = frame.pointer().mouse().x;
    state.chrome_mouse_y = frame.pointer().mouse().y;

    if (!state.preview_active && (moved || frame.pointer().buttons().pressed)) {
        state.chrome_visible = over;
    }

    state.chrome.sync(state.chrome_visible && !modal_open &&
                      !state.preview_active);

    state.chrome.speed = chrome_speed;
    screen_helpers::advance_fade(frame, state.chrome);

    if (state.chrome_was_visible && !state.chrome_visible) {
        script_edit::script_edit_panels_helpers::close_dropdowns(state,
                                                                 nullptr);
    }

    state.chrome_was_visible = state.chrome_visible;

    const float alpha = state.chrome.current;

    if (alpha > 0.0F) {
        std::optional<input_block> guard;

        // The chrome also stops taking input while it is still fading: an
        // unfinished fade is mid-motion, and a control the pointer has not
        // settled on must not react to a click that merely crossed it.
        if (state.preview_active || alpha < 1.0F ||
            block_area.contains(frame.pointer().mouse())) {
            guard.emplace(frame);
        }

        game.script_ui().draw_top_bar(frame, state, alpha);
        game.script_ui().draw_bars(frame, state, alpha);
        game.script_ui().draw_left_column(frame, state, alpha);
        game.script_work_ui().draw_right_column(frame, state, alpha);
    }
}
} // namespace manotete::game::ui

namespace manotete::game::ui::script_edit {
} // namespace manotete::game::ui::script_edit
