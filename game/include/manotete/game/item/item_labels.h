#ifndef MANOTETE_GAME_ITEM_ITEM_LABELS_H
#define MANOTETE_GAME_ITEM_ITEM_LABELS_H

#include <string>
#include <string_view>

#include "manotete/game/item/item.h"

namespace manotete::game::item {
/// Localized location label: the scene name/number, or the role/player format.
/// @throws std::bad_alloc when formatting allocates.
[[nodiscard]] std::string location_text(const location &where,
                                        std::string_view scene_name);

/// Localized system line for one action event.
/// @throws std::bad_alloc when formatting allocates.
[[nodiscard]] std::string event_text(const action_event &event);
} // namespace manotete::game::item

#endif // MANOTETE_GAME_ITEM_ITEM_LABELS_H
