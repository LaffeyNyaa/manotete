#ifndef MANOTETE_GAME_UI_CHARACTER_EDIT_PRESETS_MODAL_INTERNAL_H
#define MANOTETE_GAME_UI_CHARACTER_EDIT_PRESETS_MODAL_INTERNAL_H

#include <cstddef>
#include <optional>

#include "manotete/engine/ui/frame.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
/// The vertical gaps the modal's measured layout and its detail pane share, so
/// a change lands in both instead of drifting apart; the caption itself is the
/// theme's small text size.
inline constexpr float field_gap = 6.0F;

inline constexpr float caption_gap = 14.0F;
inline constexpr float voice_gap = 14.0F;

/// State-mutating UI helpers for the character edit presets modal internal
/// module.
struct character_edit_presets_modal_internal_helpers {
    /// Clears the caret, selection and inner scroll of the preset editors: they
    /// would otherwise carry the state of the previously open preset across a
    /// selection change, an add or a delete.
    static void reset_preset_editors(frame &frame);
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_CHARACTER_EDIT_PRESETS_MODAL_INTERNAL_H
