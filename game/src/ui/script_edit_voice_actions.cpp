#include <string>
#include <string_view>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/data/script.h"
#include "manotete/game/ui/script_edit_chrome.h"
#include "manotete/game/ui/script_edit_voice_preview.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui::script_edit {
namespace {
constexpr float status_gap = 13.0F;
constexpr float status_line_height = 22.0F;
} // namespace

float voice_actions_height() {
    return engine::ui::row_height + status_gap + status_line_height;
}
} // namespace manotete::game::ui::script_edit

namespace manotete::game::ui {
void script_editor_host::draw_voice_actions(engine::ui::frame &frame,
                                            script_state &state, float alpha,
                                            const engine::ui::rect &content,
                                            float top,
                                            data::script_line *line) const {
    core::game &game = owner();
    using namespace manotete::game::ui::script_edit;
    namespace key = engine::i18n::key;

    using engine::i18n::tr;

    const float row_height = engine::ui::row_height;
    const bool busy = state.voice_busy;
    const bool has_line = line != nullptr;
    const bool auditioning = state.voice_mode == voice_preview_mode::Audition;

    const bool can_audition =
        has_line && !busy && line->voice_ready && !line->voice.empty();

    if (script_edit::script_edit_chrome_helpers::chrome_button(
            frame, engine::ui::widget_key("voice-audition"),
            {.x = content.x, .y = top, .w = content.w, .h = row_height},
            tr(auditioning ? key::scriptVoiceAuditionStop
                           : key::scriptVoiceAudition),
            alpha, {.enabled = can_audition || auditioning}) &&
        line != nullptr) {
        if (auditioning) {
            game.script_ui().stop_voice_preview(state);
        } else if (game.script_ui().request_voice_preview(
                       state, line->voice,
                       game.script_ui().scene_of(state.scene_index)) != 0) {
            state.voice_mode = voice_preview_mode::Audition;
        }
    }

    std::string built;
    std::string_view status = state.voice_status;

    if (status.empty()) {
        if (busy) {
            built = tr(key::scriptVoiceBusy);

            if (state.voice_total > 0) {
                built += ' ';

                built += engine::i18n::format(
                    key::scriptVoiceProgress,
                    static_cast<unsigned long long>(state.voice_done),
                    static_cast<unsigned long long>(state.voice_total));
            }

            status = built;
        } else if (line != nullptr) {
            status = tr(line->voice_ready ? key::scriptVoiceGenerated
                                          : key::scriptVoiceMissing);
        } else {
            status = tr(key::scriptNoDialogue);
        }
    }

    const engine::ui::text_style muted_style = engine::ui::make_text_style(
        18, engine::ui::theme::secondary.scaled_alpha(alpha),
        engine::ui::text_align::Left, status_line_height);

    const float y = top + row_height + status_gap;

    frame.surfaces().text().draw(
        frame.surfaces().draw(), status,
        {.x = content.x, .y = y, .w = content.w, .h = status_line_height},
        muted_style);
}
} // namespace manotete::game::ui

namespace manotete::game::ui::script_edit {
} // namespace manotete::game::ui::script_edit
