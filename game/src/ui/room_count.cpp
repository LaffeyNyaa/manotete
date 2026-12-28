#include "manotete/game/ui/room_count.h"

#include <string>

namespace manotete::game::ui {
std::string format_room_count(unsigned present, unsigned limit) {
    return std::to_string(present) + "/" + std::to_string(limit);
}
} // namespace manotete::game::ui
