#ifndef MANOTETE_GAME_UI_LOBBY_INTERNAL_TYPES_H
#define MANOTETE_GAME_UI_LOBBY_INTERNAL_TYPES_H

#include <cstdint>

#include "manotete/engine/ui/types.h"

namespace manotete::game::ui {
/// The join screen shows the server list or a panel over a pending session.
enum class join_variant : std::uint8_t {
    Form = 0,
    Connecting,
    Preview,
    Failed,
};

struct button_pair {
    engine::ui::rect first;
    engine::ui::rect second;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_LOBBY_INTERNAL_TYPES_H
