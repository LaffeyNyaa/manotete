#pragma once

#include <cstddef>

namespace manotete::game::ui {

/** Writes the `present/limit` readout the room screens show into `buffer` and
    returns the number of characters written. */
std::size_t format_room_count(char *buffer, std::size_t capacity,
                              unsigned present, unsigned limit);

} // namespace manotete::game::ui
