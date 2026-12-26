#ifndef MANOTETE_GAME_UI_PLAY_VIEW_HUD_INTERNAL_TYPES_H
#define MANOTETE_GAME_UI_PLAY_VIEW_HUD_INTERNAL_TYPES_H

#include <cstdint>
#include <string_view>

namespace manotete::game::ui {
/// The two clock readings the timeline caption renders. Bundled so the seconds
/// can never land in the duration's slot.
struct timeline_marks {
    double position = 0.0;
    double duration = 0.0;
};

/// Vertical placement and pause-button width of the replay timeline row.
struct timeline_bounds {
    float actions_top = 0.0F;
    float pause_width = 0.0F;
};

/// What one HUD action button does when pressed.
enum class hud_action_kind : std::uint8_t {
    Server,
    Characters,
    History,
    Search,
    Backpack,
    Stand,
    Teleport,
    Move,
};

/// One HUD action button: what it does, the widget id it keeps and the label
/// key it draws, plus whether this room shows it at all.
struct hud_action {
    hud_action_kind kind;
    std::string_view id;
    std::string_view key;
    bool visible = true;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_PLAY_VIEW_HUD_INTERNAL_TYPES_H
