#ifndef MANOTETE_GAME_UI_CHARACTER_EDIT_PRESETS_MODAL_DETAIL_INTERNAL_TYPES_H
#define MANOTETE_GAME_UI_CHARACTER_EDIT_PRESETS_MODAL_DETAIL_INTERNAL_TYPES_H

#include "manotete/engine/ui/types.h"

namespace manotete::game::ui {
/// The four controls of the voice row plus the block height they need: the
/// three buttons keep their measured widths right-aligned and the file name
/// takes the rest, dropping the buttons to a second row when one is narrow.
struct preset_voice_boxes {
    engine::ui::rect play;
    engine::ui::rect import;
    engine::ui::rect remove;
    engine::ui::rect display;
    float block_height = 0.0F;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_CHARACTER_EDIT_PRESETS_MODAL_DETAIL_INTERNAL_TYPES_H
