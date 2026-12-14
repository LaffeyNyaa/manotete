#ifndef MANOTETE_GAME_UI_ROOM_COUNT_H
#define MANOTETE_GAME_UI_ROOM_COUNT_H

#include <string>

namespace manotete::game::ui {
/** The `present/limit` readout the room screens show. */
std::string format_room_count(unsigned present, unsigned limit);
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_ROOM_COUNT_H
