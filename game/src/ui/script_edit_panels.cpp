#include "script_edit_panels.h"

#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "mano/engine/i18n/locale.h"
#include "mano/engine/ui/theme.h"

#include "mano/game/core/state.h"
#include "mano/game/ui/screen.h"
#include "mano/game/ui/script_voice_panel.h"
#include "mano/game/ui/state.h"

#include "script_edit_chrome.h"
#include "script_edit_document.h"

namespace mano::game::ui::script_edit {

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
    std::vector<bool *> flags{&state.music_open, &state.scene_open,
                              &state.speaker_open};

    bool closed = false;

    for (std::array<bool, actor_fields> &row : state.actor_open) {
        for (bool &item : row) {
            flags.push_back(&item);
        }
    }

    for (bool *flag : flags) {
        if (flag != keep && *flag) {
            *flag = false;
            closed = true;
        }
    }

    if (keep == nullptr) {
        state.dropdown_area = {};
    }

    return closed;
}

rect editor_top_bar(const frame_state &frame) {
    return {0.0f, 0.0f, static_cast<float>(frame.dp_width), top_height};
}

rect editor_bars(const frame_state &frame) {
    return {0.0f, bars_top, static_cast<float>(frame.dp_width), bars_height};
}

rect editor_stage(const frame_state &frame) {
    return {0.0f, bars_top + bars_height, static_cast<float>(frame.dp_width),
            static_cast<float>(frame.dp_height) - bars_top - bars_height};
}

rect editor_left_column(const frame_state &frame) {
    const float content_width =
        static_cast<float>(frame.dp_width) - columns_padding_x * 2.0f;

    return {columns_padding_x, columns_top + columns_padding_y,
            content_width * 0.30f,
            static_cast<float>(frame.dp_height) - columns_top -
                columns_padding_y * 2.0f};
}

rect editor_right_column(const frame_state &frame) {
    const float content_width =
        static_cast<float>(frame.dp_width) - columns_padding_x * 2.0f;

    const float width = content_width * 0.26f;

    return {static_cast<float>(frame.dp_width) - columns_padding_x - width,
            columns_top + columns_padding_y, width,
            static_cast<float>(frame.dp_height) - columns_top -
                columns_padding_y * 2.0f};
}

void draw_script_edit_panels(core::state &game) {
    frame_state &frame = game.ui->frame();
    script_state &state = *game.script_view;

    const engine::ui::rect block_area = state.dropdown_area;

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

    // The gap between the bars and the columns belongs to the chrome: moving
    // through it must not hide the panels the pointer is heading toward.
    const rect chrome_bridge{0.0f, 0.0f, static_cast<float>(frame.dp_width),
                             left_column.y};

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
        const bool was_interactive = frame.interactive;

        if (state.preview_active || block_area.contains(frame.mouse)) {
            frame.interactive = false;
        }

        draw_top_bar(game, frame, state, alpha);
        draw_bars(game, frame, state, alpha);
        draw_left_column(game, frame, state, alpha);
        draw_right_column(game, frame, state, alpha);

        frame.interactive = was_interactive;
    }
}

} // namespace mano::game::ui::script_edit
