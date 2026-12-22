#ifndef MANOTETE_GAME_UI_SCRIPT_CAST_H
#define MANOTETE_GAME_UI_SCRIPT_CAST_H

#include <string>
#include <string_view>
#include <vector>

#include "manotete/game/core/state.h"

namespace manotete::game::ui::script_cast {
/// One character a script editor's dropdown offers: the id a change stores and
/// the name it shows.
struct character_choice {
    std::string id;
    std::string name;
};

/// The cast a script edit offers, snapshot entries first and library-only ones
/// after, deduplicated by id, so a device without the character still lists
/// the captured one and a locally re-created one never appears twice.
std::vector<character_choice> character_choices(core::state &game);

/// The expression names one character offers, the resolved (snapshot-first)
/// document's list first and the library-only ones after, deduplicated by
/// name, so a deleted expression stays selectable from the snapshot and a new
/// local one joins it. Every dropdown and its change handler read this one
/// list, so their index maps can never drift apart.
std::vector<std::string> expression_choices(core::state &game,
                                            std::string_view character_id);
} // namespace manotete::game::ui::script_cast

#endif // MANOTETE_GAME_UI_SCRIPT_CAST_H
