#ifndef MANOTETE_GAME_UI_PLAY_ITEMS_ADMIN_INTERNAL_TYPES_H
#define MANOTETE_GAME_UI_PLAY_ITEMS_ADMIN_INTERNAL_TYPES_H

#include <cstdint>

#include "manotete/engine/ui/types.h"

namespace manotete::game::ui {
/// One row's columns, bundled so the rectangle and its two action widgets can
/// never trade places at the call site.
struct items_row_boxes {
    engine::ui::rect thumb;
    engine::ui::rect name;
    engine::ui::rect location;
    engine::ui::rect edit;
    engine::ui::rect cross;
};

/// The widths a row reserves for its location column and its Edit button.
struct items_row_widths {
    float location;
    float edit;
};

/// The fade opacity and the measured Add width the header row draws with.
struct items_header_paint {
    float opacity;
    float add_width;
};

/// The measured Edit width and the fade opacity a row draws with.
struct items_row_paint {
    float edit_width;
    float opacity;
};

/// The action a row reports back to the list.
enum class items_row_action : std::uint8_t { None, Edit, Remove };
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_PLAY_ITEMS_ADMIN_INTERNAL_TYPES_H
