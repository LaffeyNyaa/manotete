#pragma once

#include <string>

namespace manotete::game::ui {
/** The `present/limit` readout the room screens show. */
std::string format_room_count(unsigned present, unsigned limit);
} // namespace manotete::game::ui
