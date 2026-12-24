#include "manotete/game/ui/room_count.h"

#include <string>

namespace manotete::game::ui {
/// The count badge is a locale-neutral numeric token, so its separator is
/// punctuation rather than a translatable word and stays out of the locale
/// tables.
/// @param present Count or index used by present.
/// @param limit Count or index used by limit.
/// @return UTF-8 text produced by the call.
/// @throws std::bad_alloc when allocating state or buffers.
std::string format_room_count(unsigned present, unsigned limit) {
    return std::to_string(present) + "/" + std::to_string(limit);
}
} // namespace manotete::game::ui
