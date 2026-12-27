#include "manotete/game/play/room_driver.h"

namespace manotete::game::play {
room_driver *room_driver::as_room_driver() { return this; }

const room_driver *room_driver::as_room_driver() const { return this; }
} // namespace manotete::game::play
