#include "manotete/game/ui/room_count.h"

#include <cstddef>
#include <cstdio>
#include <utility>

namespace manotete::game::ui {
std::size_t format_room_count(char *buffer, std::size_t capacity,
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

    return std::cmp_less(written, capacity) ? static_cast<std::size_t>(written)
                                            : capacity - 1;
}
} // namespace manotete::game::ui
