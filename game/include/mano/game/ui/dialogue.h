#pragma once

#include <cstddef>

#include <string_view>

#include "mano/engine/ui/frame.h"
#include "mano/engine/ui/types.h"

namespace mano::game::ui {

/** The typing speed both dialogue views share, in code points per second. */
inline constexpr float dialogue_typing_speed = 32.0f;

/** Typewriter progress of one dialogue line. Characters appear at a fixed rate
    and the newest one fades in, so the preview and the played game reveal a
    line exactly the same way. */
struct typewriter {
    /** Code points shown so far; the fractional part fades the edge glyph. */
    float shown = 0.0f;

    /** Code points in the whole line. */
    std::size_t length = 0;

    /** Starts a new line. */
    void reset(std::size_t codepoints);

    /** Advances the reveal one frame, never past the end of the line. */
    void advance(float delta);

    /** Reveals the rest of the line at once. */
    void finish();

    /** Whether every character of the line is visible. */
    bool complete() const;
};

/** The played game's dialogue box geometry. Hud labels around the box anchor
    to it, so resizing the box moves them along instead of stranding them at
    stale screen offsets. */
inline constexpr float play_dialogue_side = 24.0f;

inline constexpr float play_dialogue_bottom = 20.0f;
inline constexpr float play_dialogue_height = 270.0f;

/** The distance the hud labels and the action row keep above the played
    dialogue box. */
inline constexpr float play_dialogue_top_gap = 10.0f;

/** The box the played game draws its dialogue surface into. */
inline engine::ui::rect
play_dialogue_box(const engine::ui::frame_state &frame) {
    return {play_dialogue_side,
            static_cast<float>(frame.dp_height) - play_dialogue_bottom -
                play_dialogue_height,
            static_cast<float>(frame.dp_width) - play_dialogue_side * 2.0f,
            play_dialogue_height};
}

/** The geometry and colors of one dialogue panel, so screens with different
    box sizes still draw the shared surface and text. */
struct dialogue_style {
    float radius = 0.0f;
    float padding_x = 20.0f;
    float padding_top = 12.0f;
    float padding_bottom = 16.0f;
    float name_gap = 8.0f;

    /** The smallest band the speaker name keeps, so a line without a name does
        not move the body up. */
    float name_height = 0.0f;

    int name_size = 22;
    int text_size = 20;
    float text_line_height = 28.0f;

    /** Line box height of the speaker name; zero derives it from the font. */
    float name_line_height = 0.0f;

    float scroll_gutter = 10.0f;
    engine::ui::color fill{};
    engine::ui::color border{};
    engine::ui::color speaker_tint{};
    float opacity = 1.0f;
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

} // namespace mano::game::ui
