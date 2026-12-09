#pragma once

#include <cstddef>
#include <cstdio>

namespace manotete::game::ui {

/** Writes the `present/limit` readout the room screens show into `buffer` and
    returns the number of characters written. */
inline std::size_t format_room_count(char *buffer, std::size_t capacity,
                                     unsigned present, unsigned limit) {
    if (capacity == 0) {
        return 0;
    }

    const int written =
        std::snprintf(buffer, capacity, "%u/%u", present, limit);

    if (written <= 0) {
        buffer[0] = '\0';

        return 0;
    }

    return written < static_cast<int>(capacity)
               ? static_cast<std::size_t>(written)
               : capacity - 1;
}

} // namespace manotete::game::ui
