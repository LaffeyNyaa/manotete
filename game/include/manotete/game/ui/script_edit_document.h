#ifndef MANOTETE_GAME_UI_SCRIPT_EDIT_DOCUMENT_H
#define MANOTETE_GAME_UI_SCRIPT_EDIT_DOCUMENT_H

#include <cstddef>
#include <cstdint>
#include <string_view>

#include "manotete/game/core/game.h"
#include "manotete/game/data/script.h"

namespace manotete::game::ui::script_edit {
enum class edit_op : std::uint8_t { Add, Insert, Duplicate, Delete, Up, Down };

/// Which actor slot and which of its dropdowns a change targets. A struct so
/// the two indices cannot trade places.
struct speaker_field {
    std::size_t row = 0;
    std::size_t field = 0;
};
} // namespace manotete::game::ui::script_edit

#endif // MANOTETE_GAME_UI_SCRIPT_EDIT_DOCUMENT_H
