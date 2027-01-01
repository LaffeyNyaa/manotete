#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/script_types.h"
#include "manotete/game/ui/script_edit_chrome.h"
#include "manotete/game/ui/script_edit_voice_preview.h"
#include "manotete/game/ui/script_editor_host.h"

#define MANO_SCRIPT_VOICE_STATUS_GAP 13.0F
#define MANO_SCRIPT_VOICE_STATUS_LINE_HEIGHT 22.0F

float mano_script_edit_voice_actions_height(void) {
    return MANO_ROW_HEIGHT + MANO_SCRIPT_VOICE_STATUS_GAP +
           MANO_SCRIPT_VOICE_STATUS_LINE_HEIGHT;
}

void mano_script_editor_host_draw_voice_actions(
    const mano_script_editor_host_t *host, const mano_frame_t *frame,
    const mano_script_state_t *state, float alpha, mano_rect_t content,
    float top, const mano_script_line_t *line) {
    const mano_game_t *game = mano_script_editor_host_owner(host);
    const bool busy = mano_script_state_voice_busy(state);
    const bool has_line = line != NULL;

    const bool auditioning =
        mano_script_state_voice_mode(state) == MANO_VOICE_PREVIEW_MODE_AUDITION;

    const bool can_audition = has_line && !busy && line->voice_ready &&
                              line->voice != NULL && line->voice[0] != '\0';

    const char *button_key =
        auditioning ? "scriptVoiceAuditionStop" : "scriptVoiceAudition";

    const char *button_label = mano_script_tr(button_key);

    const mano_script_chrome_look_t look = {
        false,
        false,
        can_audition || auditioning,
        MANO_THEME_BODY_SIZE,
    };

    const mano_rect_t button_box = {
        content.x,
        top,
        content.w,
        MANO_ROW_HEIGHT,
    };

    if (mano_script_edit_chrome_button(
            frame,
            mano_widget_key("voice-audition", sizeof("voice-audition") - 1U),
            button_box, button_label, strlen(button_label), alpha, look) &&
        line != NULL) {
        if (auditioning) {
            mano_script_editor_host_stop_voice_preview(host, state);
        } else {
            const mano_script_edit_voice_scene_t scene =
                mano_script_editor_host_scene_of(
                    host, mano_script_state_scene_index(state));

            if (mano_script_editor_host_request_voice_preview(
                    host, state, line->voice, scene) != 0U) {
                mano_script_state_set_voice_mode(
                    state, MANO_VOICE_PREVIEW_MODE_AUDITION);
            }
        }
    }

    const char *status = mano_script_state_voice_status(state);
    char *built = NULL;

    if (status == NULL || status[0] == '\0') {
        if (busy) {
            const size_t total = mano_script_state_voice_total(state);

            if (total > 0) {
                const mano_text_result_t formatted = mano_script_format(
                    "scriptVoiceProgress",
                    (unsigned long long)mano_script_state_voice_done(state),
                    (unsigned long long)total);

                if (formatted.status == MANO_OK && formatted.text != NULL) {
                    const char *prefix = mano_script_tr("scriptVoiceBusy");
                    const size_t prefix_size = strlen(prefix);
                    const size_t suffix_size = strlen(formatted.text);
                    built = malloc(prefix_size + 1U + suffix_size + 1U);

                    if (built != NULL) {
                        memcpy(built, prefix, prefix_size);
                        built[prefix_size] = ' ';

                        memcpy(built + prefix_size + 1U, formatted.text,
                               suffix_size + 1U);

                        status = built;
                    }

                    free(formatted.text);
                }
            }

            if (built == NULL) {
                status = mano_script_tr("scriptVoiceBusy");
            }
        } else if (line != NULL) {
            status = mano_script_tr(line->voice_ready ? "scriptVoiceGenerated"
                                                      : "scriptVoiceMissing");
        } else {
            status = mano_script_tr("scriptNoDialogue");
        }
    }

    const size_t status_size = strlen(status);

    const mano_text_style_t muted_style = mano_make_text_style(
        MANO_THEME_BODY_SIZE,
        mano_color_scaled_alpha(mano_theme_secondary, alpha),
        MANO_TEXT_ALIGN_LEFT, MANO_SCRIPT_VOICE_STATUS_LINE_HEIGHT,
        MANO_FONT_FACE_BODY);

    const float y = top + MANO_ROW_HEIGHT + MANO_SCRIPT_VOICE_STATUS_GAP;

    const mano_rect_t status_box = {
        content.x,
        y,
        content.w,
        MANO_SCRIPT_VOICE_STATUS_LINE_HEIGHT,
    };

    mano_surface_painter_draw_text(mano_frame_surfaces(frame), status_box,
                                   status, status_size, &muted_style);

    free(built);
    (void)game;
}
