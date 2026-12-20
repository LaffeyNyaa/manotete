#include "manotete/game/ui/room_count.h"

#include <string>

namespace manotete::game::ui {
/// The count badge is a locale-neutral numeric token, so its separator is
/// punctuation rather than a translatable word and stays out of the locale
/// tables.
std::string format_room_count(unsigned present, unsigned limit) {
    return std::to_string(present) + "/" + std::to_string(limit);
}
} // namespace manotete::game::ui
