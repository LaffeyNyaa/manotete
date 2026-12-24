#ifndef MANOTETE_GAME_UI_TEXT_SHADOW_H
#define MANOTETE_GAME_UI_TEXT_SHADOW_H

#include <string_view>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"

namespace manotete::game::ui {
/// How far the black copy sits behind a line of text drawn over uncontrolled
/// footage; one shared value keeps every such line offset the same way.
inline constexpr float text_shadow_offset = 1.0F;

struct text_shadow_helpers {
    /// Paints the black offset copy that shadows the line drawn after it, so
    /// text over the played stage or the backdrop footage stays readable. The
    /// copy reuses the caller's box and style, so wrapping, measurement and
    /// reveal land on the same glyphs, and the caller passes the opacity it
    /// wants the shadow to fade with.
    static void draw_text_shadow(engine::ui::frame &frame,
                                 std::string_view text,
                                 const engine::ui::rect &box,
                                 const engine::ui::text_style &style,
                                 float alpha);
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_TEXT_SHADOW_H
