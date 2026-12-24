#ifndef MANOTETE_GAME_UI_CARDS_H
#define MANOTETE_GAME_UI_CARDS_H

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/ui/card_surface.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::core {
class game;
}

namespace manotete::game::ui {
using engine::ui::frame;
using engine::ui::rect;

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

card_grid_layout measure_card_grid(const rect &area, std::size_t count,
                                   bool plus,
                                   const card_grid_style &style = {});

enum class card_dialog_action : std::uint8_t { None, Confirm, Cancel };

/// Whether a message modal has fully closed, so its text may be released
/// without resizing the dialog while it is still fading out.
bool message_modal_closed(const fade &modal);

struct cards_helpers {
    /// Draws a wrapped grid of cards followed by a plus card whose label is
    /// `plus_label`; an empty label leaves the plus card out. A non-null
    /// `reorder` turns body presses into drag reordering instead of clicks.
    static card_grid_result
    draw_card_grid(frame &frame, std::string_view family, const rect &area,
                   const std::vector<card_view> &cards,
                   std::string_view plus_label,
                   const card_grid_style &style = default_card_grid_style,
                   reorder_list_view *reorder = nullptr, float opacity = 1.0F);

    static card_dialog_action draw_delete_modal(frame &frame, float opacity,
                                                bool interactive,
                                                std::string_view text);

    /// Draws the dialog of an import that is waiting for its answer; `cancel`
    /// leaves the footer without the cancel button.
    static card_dialog_action
    draw_package_modal(frame &frame, float opacity, bool interactive,
                       std::string_view title, std::string_view text,
                       std::string_view confirm, bool cancel,
                       bool danger = false);

    static card_dialog_action draw_message_modal(frame &frame, float opacity,
                                                 bool interactive,
                                                 std::string_view title,
                                                 std::string_view text);
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_CARDS_H
