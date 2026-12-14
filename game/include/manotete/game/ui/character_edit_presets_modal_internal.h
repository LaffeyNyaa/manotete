#ifndef MANOTETE_GAME_UI_CHARACTER_EDIT_PRESETS_MODAL_INTERNAL_H
#define MANOTETE_GAME_UI_CHARACTER_EDIT_PRESETS_MODAL_INTERNAL_H

#include <cstddef>
#include <optional>

#include "manotete/engine/ui/frame.h"
#include "manotete/game/core/state.h"
#include "manotete/game/data/model.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
/** The caption size and the vertical gaps the modal's measured layout and its
    detail pane share, so a change lands in both instead of drifting apart. */
inline constexpr int caption_size = 16;

inline constexpr float field_gap = 6.0f;
inline constexpr float caption_gap = 14.0f;
inline constexpr float voice_gap = 14.0f;

/** Lays out the left preset-name column inside its framed panel and reports the
    pressed row, or null. */
std::optional<std::size_t>
draw_preset_names(core::state &game, frame_state &frame, data::character &entry,
                  character_state &view, const rect &content, float body_bottom,
                  bool ready, float alpha);

/** Lays out the right detail pane of the preset the list selected, including
    its recorded-voice preview button. */
void draw_preset_detail(core::state &game, frame_state &frame,
                        data::character &entry, character_state &view,
                        const rect &pane, float body_bottom, bool ready,
                        float alpha);

/** Stops the preview once the modal stops being interactive or the list moved
    the selection to another preset. */
void sync_preset_preview(core::state &game, data::character &entry,
                         character_state &view, bool ready);

/** Clears the caret, selection and inner scroll of the preset editors: they
    would otherwise carry the state of the previously open preset across a
    selection change, an add or a delete. */
void reset_preset_editors(frame_state &frame);
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_CHARACTER_EDIT_PRESETS_MODAL_INTERNAL_H
