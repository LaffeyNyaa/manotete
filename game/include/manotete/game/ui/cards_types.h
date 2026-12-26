#ifndef MANOTETE_GAME_UI_CARDS_TYPES_H
#define MANOTETE_GAME_UI_CARDS_TYPES_H

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/ui/card_surface_types.h"

namespace manotete::game::ui {
struct card_view {
    std::string_view name;
    engine::gpu::texture_id image = engine::gpu::texture_none;
    float image_aspect = 1.0F;
    card_fit fit = card_fit::Fill;
    engine::ui::color name_tint = engine::ui::theme::body_text;
    bool selected = false;
    bool disabled = false;
    bool deletable = false;
};

struct card_grid_style {
    float width = 162.0F;
    float height = 242.0F;
    float gap = 12.0F;
};

/// The grid metrics a screen gets when it does not restyle the cards.
inline constexpr card_grid_style default_card_grid_style{};

struct card_grid_result {
    std::optional<std::size_t> pressed;
    std::optional<std::size_t> deleted;
    bool plus_pressed = false;
    std::optional<std::size_t> moved_from;
    std::optional<std::size_t> moved_to;
};

struct card_grid_layout {
    std::size_t columns = 1;
    std::size_t rows = 0;
    float height = 0.0F;
};

enum class card_dialog_action : std::uint8_t { None, Confirm, Cancel };
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_CARDS_TYPES_H
