#ifndef MANOTETE_GAME_UI_DIALOGUE_H
#define MANOTETE_GAME_UI_DIALOGUE_H

#include <cstddef>
#include <string_view>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"

namespace manotete::game::ui {
/** The typing speed both dialogue views share, in code points per second. */
inline constexpr float dialogue_typing_speed = 32.0F;

/** The share of a dialogue line's opacity its 1dp black shadow copy fades with,
    matching the backdrop subtitle so a line drawn over the stage reads as depth
    rather than a second stroke. */
inline constexpr float dialogue_shadow_alpha_share = 0.65F;

/** Typewriter progress of one dialogue line. Characters appear at a fixed rate
    and the newest one fades in, so the preview and the played game reveal a
    line exactly the same way. */
struct typewriter {
    /** Code points shown so far; the fractional part fades the edge glyph. */
    float shown = 0.0F;

    std::size_t length = 0;

    void reset(std::size_t codepoints);

    void advance(float delta);

    void finish();

    [[nodiscard]] bool complete() const;
};

/** The played game's dialogue box geometry. Hud labels around the box anchor
    to it, so resizing the box moves them along instead of stranding them at
    stale screen offsets. */
inline constexpr float play_dialogue_side = 24.0F;

inline constexpr float play_dialogue_bottom = 20.0F;
inline constexpr float play_dialogue_height = 270.0F;

/** The distance the hud labels and the action row keep above the played
    dialogue box. */
inline constexpr float play_dialogue_top_gap = 10.0F;

engine::ui::rect play_dialogue_box(const engine::ui::frame_state &frame);

/** The geometry and colors of one dialogue panel, so screens with different
    box sizes still draw the shared surface and text. */
struct dialogue_style {
    float radius = 0.0F;
    float padding_x = 20.0F;
    float padding_top = 12.0F;
    float padding_bottom = 16.0F;
    float name_gap = 8.0F;

    /** The smallest band the speaker name keeps, so a line without a name does
        not move the body up. */
    float name_height = 0.0F;

    int name_size = engine::ui::theme::section_size;
    int text_size = 20;
    float text_line_height = 28.0F;

    /** Line box height of the speaker name; zero derives it from the font. */
    float name_line_height = 0.0F;

    float scroll_gutter = engine::ui::widget_detail::scroll_gutter;
    engine::ui::color fill{};
    engine::ui::color border{};
    engine::ui::color speaker_tint{};
    float opacity = 1.0F;

    /** Whether the rounded surface is painted at all. A dialogue that floats
        straight over the stage wants neither the fill nor the stroke, so it
        clears this and keeps only the text; a dialogue set inside a panel still
        draws its framed background. */
    bool panel = true;

    /** Paints the shared 1dp black copy behind each text line so the speaker,
        the body and any annotation stay readable over uncontrolled footage. Off
        where the dialogue sits on its own opaque surface. */
    bool text_shadow = false;
};

/** Draws the rounded surface and returns the box left for its content. */
engine::ui::rect dialogue_panel(engine::ui::frame_state &frame,
                                const engine::ui::rect &box,
                                const dialogue_style &style);

/** Draws the speaker and the typewritten body inside `content`; the body ends
    at `body_bottom` and scrolls there when the text is taller. A null `typer`
    shows the whole text, which the editor uses while editing. */
void dialogue_body(engine::ui::frame_state &frame,
                   const engine::ui::rect &content, float body_bottom,
                   std::string_view speaker, std::string_view text,
                   const typewriter *typer, const dialogue_style &style,
                   engine::ui::widget_id scroll_id);
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_DIALOGUE_H
