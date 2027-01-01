#include "manotete/game/ui/script_edit_dialogue.h"

#include <string.h>

#include "manotete/engine/ui/color.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model_types.h"
#include "manotete/game/data/script_types.h"
#include "manotete/game/ui/dialogue.h"
#include "manotete/game/ui/script_edit_document.h"
#include "manotete/game/ui/script_editor_host.h"

#define MANO_SCRIPT_EDIT_DIALOGUE_LEFT 0.06F
#define MANO_SCRIPT_EDIT_DIALOGUE_BOTTOM 0.08F
#define MANO_SCRIPT_EDIT_DIALOGUE_WIDTH 0.88F
#define MANO_SCRIPT_EDIT_DIALOGUE_HEIGHT 210.0F

static mano_color_t
mano_script_edit_character_tint(const mano_character_t *speaker) {
    if (speaker == NULL) {
        return mano_theme_body_text_hover;
    }

    const mano_color_t tint = {
        speaker->color[0],
        speaker->color[1],
        speaker->color[2],
        255,
    };

    return tint;
}

void mano_script_editor_host_draw_script_dialogue(
    const mano_script_editor_host_t *host, const mano_frame_t *frame,
    const mano_script_line_t *line, const mano_typewriter_t *typer) {
    if (host == NULL || frame == NULL || line == NULL) {
        return;
    }

    const float width =
        (float)mano_frame_metrics_dp_width(mano_frame_metrics_of(frame));

    const float height =
        (float)mano_frame_metrics_dp_height(mano_frame_metrics_of(frame));

    const mano_character_t *speaker =
        line->speaker != NULL && line->speaker[0] != '\0'
            ? mano_script_editor_host_character_by_id(host, line->speaker,
                                                      strlen(line->speaker))
            : NULL;

    const char *name = speaker != NULL ? speaker->name : "";

    const size_t name_size =
        speaker != NULL && speaker->name != NULL ? strlen(speaker->name) : 0;

    mano_dialogue_style_t style;
    memset(&style, 0, sizeof(style));
    style.radius = MANO_THEME_PANEL_RADIUS;
    style.padding_x = 20.0F;
    style.padding_top = 16.0F;
    style.padding_bottom = 16.0F;
    style.name_gap = 8.0F;
    style.name_size = 20;
    style.name_line_height = 26.0F;
    style.name_height = 34.0F;
    style.text_size = MANO_THEME_SECTION_SIZE;
    style.text_line_height = 30.0F;
    style.scroll_gutter = MANO_SCROLL_GUTTER;
    style.fill = mano_color_with_alpha(mano_theme_dialog, 0xEE);
    style.border = mano_theme_border_strong;
    style.speaker_tint = mano_script_edit_character_tint(speaker);

    const mano_rect_t box = {
        width * MANO_SCRIPT_EDIT_DIALOGUE_LEFT,
        (height * (1.0F - MANO_SCRIPT_EDIT_DIALOGUE_BOTTOM)) -
            MANO_SCRIPT_EDIT_DIALOGUE_HEIGHT,
        width * MANO_SCRIPT_EDIT_DIALOGUE_WIDTH,
        MANO_SCRIPT_EDIT_DIALOGUE_HEIGHT,
    };

    const mano_rect_t content = mano_dialogue_panel(frame, box, &style);

    const mano_dialogue_lines_t lines = {
        name,
        name_size,
        line->text != NULL ? line->text : "",
        line->text != NULL ? strlen(line->text) : 0,
    };

    mano_dialogue_body(frame, content, mano_rect_bottom(content), lines, typer,
                       &style,
                       mano_widget_key(MANO_SCRIPT_EDIT_DIALOGUE_SCROLL_NAME,
                                       MANO_SCRIPT_EDIT_DIALOGUE_SCROLL_SIZE));
}
