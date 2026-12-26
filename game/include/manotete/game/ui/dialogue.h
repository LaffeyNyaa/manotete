#ifndef MANOTETE_GAME_UI_DIALOGUE_H
#define MANOTETE_GAME_UI_DIALOGUE_H

#include <cstddef>
#include <string_view>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/ui/dialogue_types.h"
#include "manotete/game/ui/typewriter.h"

namespace manotete::game::ui {
/// The typing speed both dialogue views share, in code points per second.
inline constexpr float dialogue_typing_speed = 32.0F;

/// The share of a dialogue line's opacity its 1dp black shadow copy fades with,
/// matching the backdrop subtitle so a line drawn over the stage reads as depth
/// rather than a second stroke.
inline constexpr float dialogue_shadow_alpha_share = 0.65F;

/// The played game's dialogue box geometry. Hud labels around the box anchor
/// to it, so resizing the box moves them along instead of stranding them at
/// stale screen offsets.
inline constexpr float play_dialogue_side = 24.0F;

inline constexpr float play_dialogue_bottom = 20.0F;
inline constexpr float play_dialogue_height = 270.0F;

/// The distance the hud labels and the action row keep above the played
/// dialogue box.
inline constexpr float play_dialogue_top_gap = 10.0F;

engine::ui::rect play_dialogue_box(const engine::ui::frame &frame);

struct dialogue_helpers {
    /// Draws the rounded surface and returns the box left for its content.
    static engine::ui::rect dialogue_panel(engine::ui::frame &frame,
                                           const engine::ui::rect &box,
                                           const dialogue_style &style);

    /// Draws the speaker and the typewritten body inside `content`; the body
    /// ends at `body_bottom` and scrolls there when the text is taller. A null
    /// `typer` shows the whole text, which the editor uses while editing.
    static void dialogue_body(engine::ui::frame &frame,
                              const engine::ui::rect &content,
                              float body_bottom, const dialogue_lines &lines,
                              const typewriter *typer,
                              const dialogue_style &style,
                              engine::ui::widget_id scroll_id);
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_DIALOGUE_H
