#ifndef MANOTETE_ENGINE_UI_TOUCH_INPUT_TYPES_H
#define MANOTETE_ENGINE_UI_TOUCH_INPUT_TYPES_H

#include <cstdint>

#include "manotete/engine/ui/types.h"

namespace manotete::engine::ui::touch_detail {
struct finger {
    std::uint64_t id = 0;
    point position{};
    point start{};
    std::uint64_t started_ms = 0;
};
} // namespace manotete::engine::ui::touch_detail

#endif // MANOTETE_ENGINE_UI_TOUCH_INPUT_TYPES_H
