#ifndef MANOTETE_GAME_UI_PLAY_LAYOUT_H
#define MANOTETE_GAME_UI_PLAY_LAYOUT_H
#include <array>
#include <cstdint>
#include <string_view>

#include "manotete/engine/ui/types.h"
#include "manotete/game/play/driver.h"

namespace manotete::game::ui {
using engine::ui::rect;
using engine::ui::text_style;

struct bots_body_boxes {
    rect list;
    float buttons_y = 0.0F;
    rect pane;
};

struct chat_row {
    rect input = {};
    rect preset = {};
    rect tone = {};
    rect expression = {};
    rect send = {};
    float preset_text = 0.0F;
    float preset_label = 0.0F;
    float tone_text = 0.0F;
    float tone_label = 0.0F;
    float expression_text = 0.0F;
    float expression_label = 0.0F;
    float send_text = 0.0F;
    float send_label = 0.0F;
};

struct chat_row_controls {
    bool tone;
    bool preset;
};

struct chat_row_widths {
    float preset = 0.0F;
    float tone = 0.0F;
    float expression = 0.0F;
    float send = 0.0F;
    bool wrapped = false;
};

struct chat_row_measure {
    float preset = 0.0F;
    float preset_tight = 0.0F;
    float preset_text = 0.0F;

    float tone = 0.0F;
    float tone_tight = 0.0F;
    float tone_text = 0.0F;

    float expression = 0.0F;
    float expression_tight = 0.0F;
    float expression_text = 0.0F;

    float send = 0.0F;
    float send_tight = 0.0F;
    float send_text = 0.0F;

    bool has_tone = false;
    bool has_preset = false;
};

struct history_paint {
    play::driver *driver = nullptr;
    float opacity = 0.0F;
    float text_width = 0.0F;
    float column_width = 0.0F;
    float play_width = 0.0F;
    std::string_view play_label;
    std::string_view stop_label;
    text_style body_style;
    text_style distant_style;
    text_style small_style;
};

struct hud_action_rows {
    std::array<int, 7> row{};
    int count = 1;
};

struct panel_flags {
    bool login;
    bool kick;
    bool broadcast;
    bool bots;
    bool bots_add;
    bool script;
    bool script_add;
    bool script_delete;
    bool items;
    bool items_editor;
    bool items_remove;
    bool backpack;
    bool backpack_give;
};

struct script_window_boxes {
    rect list_box;
    rect pane;
    rect footer;
    float buttons_y = 0.0F;
};

struct scroll_geometry {
    float offset = 0.0F;
    float stride = 0.0F;

    /// The rows' total height, so a row knows whether the region it sits in
    /// actually scrolls and has to keep clear of the bar.
    float content = 0.0F;
};

struct details_lines {
    float top = 0.0F;
    float opacity = 1.0F;
};

struct admin_column_metrics {
    float column_width;
    float offset;
    float opacity;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_PLAY_LAYOUT_H
