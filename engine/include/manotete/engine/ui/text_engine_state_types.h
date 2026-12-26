#ifndef MANOTETE_ENGINE_UI_TEXT_ENGINE_STATE_TYPES_H
#define MANOTETE_ENGINE_UI_TEXT_ENGINE_STATE_TYPES_H

#include <cstdint>
#include <memory>

#include "manotete/engine/ui/text_layout.h"

namespace manotete::engine::ui::text_detail {
/// One cached layout with the clock reading of its last use. The layout is
/// shared with callers, so evicting this entry cannot dangle a layout that a
/// caller still reads.
struct layout_cache_entry {
    std::shared_ptr<const text_layout> layout;
    std::uint64_t used = 0;
};
} // namespace manotete::engine::ui::text_detail

#endif // MANOTETE_ENGINE_UI_TEXT_ENGINE_STATE_TYPES_H
