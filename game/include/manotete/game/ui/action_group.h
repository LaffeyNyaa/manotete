#ifndef MANOTETE_GAME_UI_ACTION_GROUP_H
#define MANOTETE_GAME_UI_ACTION_GROUP_H

#include <cstddef>
#include <span>
#include <string_view>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/ui/screen.h"

namespace manotete::game::ui {
/** A band of equal-width action buttons that fills its column and folds onto
    more rows rather than clipping or spilling when that column narrows. The
    recording manager's library actions and the lobby toolbar's server actions
    share this one rule so the fold never drifts between them. */
struct action_group {
    /** Width every button in the band takes. */
    float width = 0.0F;

    /** How many buttons share one row before the band folds. */
    std::size_t columns = 1;

    /** Space between buttons and between the folded rows. */
    float gap = 8.0F;

    /** Height of a single button row. */
    float row_height = 36.0F;
};

/** The shared width and fold column count for `labels` laid out across
    `content`: the band fills the width, and once the widest current-language
    label no longer fits at `columns` it drops to fewer columns rather than
    clipping or overflowing the column. A one-column band keeps at least the
    measured width so a huge label still reads. */
action_group measure_action_group(const engine::ui::frame_state &frame,
                                  const engine::ui::rect &content,
                                  std::span<const std::string_view> labels,
                                  const button_metrics &metrics, float gap,
                                  float row_height);

/** The vertical space a `group` holding `count` buttons needs once folded. */
float action_group_band(const action_group &group, std::size_t count);

/** The box of the button at `index` inside a `group` anchored at `origin`: it
    steps across its row and folds to the next once the row's columns are spent.
 */
engine::ui::rect action_group_cell(const action_group &group,
                                   const engine::ui::point &origin,
                                   std::size_t index);
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_ACTION_GROUP_H
