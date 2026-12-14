#ifndef MANOTETE_GAME_UI_SCRIPT_EDIT_DOCUMENT_H
#define MANOTETE_GAME_UI_SCRIPT_EDIT_DOCUMENT_H

#include <cstddef>
#include <cstdint>
#include <string>

#include "manotete/game/core/state.h"
#include "manotete/game/data/script.h"

namespace manotete::game::ui::script_edit {
/** What a scene or line operation button does. */
enum class edit_op : std::uint8_t { Add, Insert, Duplicate, Delete, Up, Down };

/** The script the editor is showing, or null when it vanished. */
data::script_document *current_script(core::state &game);

/** The map the script binds to, or null when it has none or it is missing. */
const data::map *bound_map(core::state &game);

/** The scene or line the editor selects, or null when the selection is empty.
 */
data::script_scene_entry *selected_scene(core::state &game);

data::script_line *selected_line(core::state &game);

/** The character with `id`, or null when the project has none. */
const data::character *character_by_id(core::state &game,
                                       const std::string &id);

/** Writes the script back to disk and shows the saved readout. */
void save_script(core::state &game);

/** Shows the saved readout without touching the disk. */
void mark_script_saved(core::state &game);

/** Which actor slot and which of its dropdowns a change targets. A struct so
    the two indices cannot trade places. */
struct speaker_field {
    std::size_t row = 0;
    std::size_t field = 0;
};

/** Points one actor slot at the option at `index` of its dropdown. */
void apply_actor_change(core::state &game, const speaker_field &target,
                        int index);

/** Runs a scene or line operation on the selected one. */
void run_scene_op(core::state &game, edit_op op);

void run_line_op(core::state &game, edit_op op);

/** Opens the delete confirmation for the selected scene (0) or line (1). */
void open_script_delete(core::state &game, int target);
} // namespace manotete::game::ui::script_edit

#endif // MANOTETE_GAME_UI_SCRIPT_EDIT_DOCUMENT_H
