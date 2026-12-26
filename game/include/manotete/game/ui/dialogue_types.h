#ifndef MANOTETE_GAME_UI_DIALOGUE_TYPES_H
#define MANOTETE_GAME_UI_DIALOGUE_TYPES_H

#include <string_view>

#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"

namespace manotete::game::ui {
/// The geometry and colors of one dialogue panel, so screens with different
/// box sizes still draw the shared surface and text.
struct dialogue_style {
    float radius = 0.0F;
    float padding_x = 20.0F;
    float padding_top = 12.0F;
    float padding_bottom = 16.0F;
    float name_gap = 8.0F;

    /// The smallest band the speaker name keeps, so a line without a name does
    /// not move the body up.
    float name_height = 0.0F;

    int name_size = engine::ui::theme::section_size;
    int text_size = 20;
    float text_line_height = 28.0F;

    /// Line box height of the speaker name; zero derives it from the font.
    float name_line_height = 0.0F;

    float scroll_gutter = engine::ui::widget_detail::scroll_gutter;
    engine::ui::color fill{};
    engine::ui::color border{};
    engine::ui::color speaker_tint{};
    float opacity = 1.0F;

    /// Whether the rounded surface is painted at all. A dialogue that floats
    /// straight over the stage wants neither the fill nor the stroke, so it
    /// clears this and keeps only the text; a dialogue set inside a panel still
    /// draws its framed background.
    bool panel = true;

    /// Paints the shared 1dp black copy behind each text line so the speaker,
    /// the body and any annotation stay readable over uncontrolled footage. Off
    /// where the dialogue sits on its own opaque surface.
    bool text_shadow = false;
};

/// The speaker caption and body of one dialogue line, bundled so their
/// adjacent string_views cannot trade places at a call site.
struct dialogue_lines {
    std::string_view speaker;
    std::string_view text;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_DIALOGUE_TYPES_H
