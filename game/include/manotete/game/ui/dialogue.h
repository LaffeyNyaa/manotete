#ifndef MANO_GAME_UI_DIALOGUE_H
#define MANO_GAME_UI_DIALOGUE_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/types.h"

/// Typing speed shared by the dialogue views, in code points per second.
#define MANO_DIALOGUE_TYPING_SPEED 32.0F

/// Share of a dialogue line's opacity its 1dp black shadow copy fades with.
#define MANO_DIALOGUE_SHADOW_ALPHA_SHARE 0.65F

#define MANO_PLAY_DIALOGUE_SIDE 24.0F
#define MANO_PLAY_DIALOGUE_BOTTOM 20.0F
#define MANO_PLAY_DIALOGUE_HEIGHT 270.0F
#define MANO_PLAY_DIALOGUE_TOP_GAP 10.0F

/// Typewriter progress of one dialogue line. Characters appear at a fixed rate
/// and the newest one fades in; the fractional part of `shown` fades the edge
/// glyph.
typedef struct mano_typewriter {
    float shown;
    size_t length;
} mano_typewriter_t;

/// Geometry and colors of one dialogue panel.
typedef struct mano_dialogue_style {
    float radius;
    float padding_x;
    float padding_top;
    float padding_bottom;
    float name_gap;
    float name_height;
    int name_size;
    int text_size;
    float text_line_height;
    float name_line_height;
    float scroll_gutter;
    mano_color_t fill;
    mano_color_t border;
    mano_color_t speaker_tint;
    float opacity;
    bool panel;
    bool text_shadow;
} mano_dialogue_style_t;

/// The speaker caption and body of one dialogue line, bundled so the two
/// borrowed texts cannot trade places at a call site.
typedef struct mano_dialogue_lines {
    const char *speaker;
    size_t speaker_size;
    const char *text;
    size_t text_size;
} mano_dialogue_lines_t;

/// The opacity and speaker heading height the dialogue body paints under.
typedef struct mano_text_body_layout {
    float opacity;
    float name_height;
} mano_text_body_layout_t;

/// @return The played game's dialogue box geometry in dp.
mano_rect_t mano_play_dialogue_box(const mano_frame_t *frame);

/// Draws the rounded surface and returns the box left for its content.
mano_rect_t mano_dialogue_panel(mano_frame_t *frame, mano_rect_t box,
                                const mano_dialogue_style_t *style);

/// Draws the speaker and typewritten body inside `content`; `typer` may be NULL
/// to show the whole text, as the editor does while editing.
void mano_dialogue_body(mano_frame_t *frame, mano_rect_t content,
                        float body_bottom, mano_dialogue_lines_t lines,
                        const mano_typewriter_t *typer,
                        const mano_dialogue_style_t *style,
                        mano_widget_id_t scroll_id);

/// Starts typing a line of `codepoints` code points.
void mano_typewriter_reset(mano_typewriter_t *typer, size_t codepoints);

/// Advances `typer` by `delta` seconds.
void mano_typewriter_advance(mano_typewriter_t *typer, float delta);

/// Reveals the whole line at once.
void mano_typewriter_finish(mano_typewriter_t *typer);

/// @return True when every code point of `typer` is revealed.
bool mano_typewriter_complete(const mano_typewriter_t *typer);

#endif // MANO_GAME_UI_DIALOGUE_H
