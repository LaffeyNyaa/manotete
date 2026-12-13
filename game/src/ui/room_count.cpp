#include "manotete/game/ui/room_count.h"

#include <format>
#include <string>

namespace manotete::game::ui {
std::string format_room_count(unsigned present, unsigned limit) {
    return std::format("{}/{}", present, limit);
}
} // namespace manotete::game::ui
