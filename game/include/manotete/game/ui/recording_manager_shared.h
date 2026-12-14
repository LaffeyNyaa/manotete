#ifndef MANOTETE_GAME_UI_RECORDING_MANAGER_SHARED_H
#define MANOTETE_GAME_UI_RECORDING_MANAGER_SHARED_H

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

column_boxes column_layout(const engine::ui::frame_state &frame);

void clamp_selection(core::state &game, recording_manager_state &state);

void reset_scroll(engine::ui::frame_state &frame,
                  recording_manager_state &state);

void reveal_selection(engine::ui::frame_state &frame,
                      recording_manager_state &state,
                      const engine::ui::rect &viewport, float content_height);

std::string wall_clock(std::int64_t epoch_ms);

std::string thumbnail_path(const recording::recording_info &entry);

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

#endif // MANOTETE_GAME_UI_RECORDING_MANAGER_SHARED_H
