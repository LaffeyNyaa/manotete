#include "mano/game/ui/script_voice_panel.h"

#include <algorithm>
#include <string>
#include <string_view>

#include "mano/engine/i18n/locale.h"
#include "mano/engine/ui/theme.h"

#include "mano/game/core/state.h"
#include "mano/game/data/model.h"
#include "mano/game/data/script.h"
#include "mano/game/ui/online_api_dialog.h"
#include "mano/game/ui/script_voice.h"
#include "mano/game/ui/state.h"

#include "script_edit_chrome.h"
#include "script_edit_document.h"
#include "script_edit_panels.h"
#include "script_edit_voice_preview.h"

namespace mano::game::ui::script_edit {

namespace {

using engine::ui::corners;
using engine::ui::row_height;

constexpr float online_check_size = 24.0f;
constexpr float online_row_gap = 10.0f;

constexpr float online_row_height =
    online_check_size + 6.0f + row_height + online_row_gap;

struct online_row_fit {
    int label_size = 11;
    int caption_size = 11;
    float label_width = 0.0f;
    float caption_width = 0.0f;
};

online_row_fit fit_online_row(frame_state &frame, std::string_view label,
                              std::string_view caption, float width,
                              float alpha) {
    for (int size = 15; size >= 11; --size) {
        const int caption_size = std::max(11, size - 2);

        const float label_width = frame.text->measure(
            label, make_style(size, faded(engine::ui::theme::body_text, alpha),
                              text_align::Right, online_check_size));

        const float caption_width = frame.text->measure(
            caption,
            make_style(caption_size, faded(engine::ui::theme::secondary, alpha),
                       text_align::Left, online_check_size));

        if (online_check_size + 16.0f + label_width + caption_width <= width) {
            return {size, caption_size, label_width, caption_width};
        }
    }

    online_row_fit fit;

    fit.label_width = frame.text->measure(
        label,
        make_style(fit.label_size, faded(engine::ui::theme::body_text, alpha),
                   text_align::Right, online_check_size));

    fit.caption_width = frame.text->measure(
        caption,
        make_style(fit.caption_size, faded(engine::ui::theme::secondary, alpha),
                   text_align::Left, online_check_size));

    return fit;
}

void draw_online_row(frame_state &frame, core::state &game, float alpha,
                     online_api_state &online, const rect &content, float top,
                     online_config_dialog dialog, std::string_view label,
                     widget_id check_id, widget_id config_id) {
    const std::string_view caption =
        engine::i18n::tr(engine::i18n::key::scriptVoiceOnline);

    const online_row_fit fit =
        fit_online_row(frame, label, caption, content.w, alpha);

    const rect check_box{content.x, top, online_check_size, online_check_size};

    const bool checked = online_api_dialog::online_checked(game, dialog);
    const bool enabled = online_api_dialog::online_switch_enabled(game, dialog);

    if (chrome_checkbox(frame, check_id, check_box, checked, alpha, enabled) !=
        checked) {
        online_api_dialog::toggle_online(game, dialog);
    }

    frame.text->draw(
        *frame.draw, caption,
        {check_box.right() + 8.0f, top, fit.caption_width, online_check_size},

        make_style(fit.caption_size, faded(engine::ui::theme::secondary, alpha),
                   text_align::Left, online_check_size));

    frame.text->draw(*frame.draw, label,

                     {content.right() - fit.label_width, top, fit.label_width,
                      online_check_size},

                     make_style(fit.label_size,
                                faded(engine::ui::theme::body_text, alpha),
                                text_align::Right, online_check_size));

    const std::string_view config_label =
        engine::i18n::tr(engine::i18n::key::roomConfigureOnlineApi);

    int config_size = 16;
    float config_width = 0.0f;

    for (; config_size > 11; --config_size) {
        config_width =
            chrome_button_width(frame, config_label, config_size, 8.0f);

        if (config_width <= content.w) {
            break;
        }
    }

    config_width = std::min(
        content.w, chrome_button_width(frame, config_label, config_size, 8.0f));

    const rect config_box{content.right() - config_width,
                          top + online_check_size + 6.0f, config_width,
                          row_height};

    if (chrome_button(frame, config_id, config_box, config_label, alpha, false,
                      false, checked, config_size)) {
        online_api_dialog::open_config(game, online, dialog);
    }
}

} // namespace

void draw_right_column(core::state &game, frame_state &frame,
                       script_state &state, float alpha) {
    const rect panel = editor_right_column(frame);
    const corners radius{engine::ui::theme::panel_radius};

    frame.draw->fill_rounded(
        panel, faded(engine::ui::theme::panel.with_alpha(0xF0), alpha), radius);

    frame.draw->stroke(panel, faded(engine::ui::theme::border, alpha), radius,
                       engine::ui::theme::stroke);

    const rect content{
        panel.x + engine::ui::theme::stroke + panel_padding_x,
        panel.y + engine::ui::theme::stroke + panel_padding_y,
        panel.w - (engine::ui::theme::stroke + panel_padding_x) * 2.0f, 0.0f};

    float y = content.y + section_margin_top;

    chrome_section_title(
        frame, {content.x, y - section_glyph_offset, content.w, section_height},

        engine::i18n::tr(engine::i18n::key::scriptVoiceTitle), alpha);

    y += section_line_height + section_margin_bottom;

    draw_online_row(frame, game, alpha, state.online_api, content, y,
                    online_config_dialog::Mt,
                    engine::i18n::tr(engine::i18n::key::roomOnlineMtModel),
                    widget_key("voice-online-mt"),
                    widget_key("voice-config-online-mt"));

    y += online_row_height;

    draw_online_row(frame, game, alpha, state.online_api, content, y,
                    online_config_dialog::Tts,
                    engine::i18n::tr(engine::i18n::key::roomOnlineTtsModel),
                    widget_key("voice-online-tts"),
                    widget_key("voice-config-online-tts"));

    y += online_row_height;

    data::script_line *line = selected_line(game);

    std::string language =
        std::string(engine::i18n::tr(engine::i18n::key::scriptNone));

    if (line != nullptr) {
        std::string speaker = line->speaker;

        if (speaker.empty() && !line->actors.empty()) {
            speaker = line->actors.front().character_id;
        }

        const data::character *character = character_by_id(game, speaker);

        if (character != nullptr) {
            language = data::tts_label(character->speech_language);
        }
    }

    const text_style muted_style =
        make_style(18, faded(engine::ui::theme::secondary, alpha),
                   text_align::Left, 22.0f);

    frame.text->draw(*frame.draw, language, {content.x, y, content.w, 22.0f},
                     muted_style);

    y += 22.0f + 12.0f + 9.0f;

    const float button_width = content.w;
    const bool busy = state.voice_busy;
    const bool has_line = line != nullptr;

    const bool can_generate =
        has_line && !busy &&
        script_voice::generatable(game, state.scene_index, state.line_index);

    const bool can_generate_all = !busy && script_voice::any_generatable(game);

    const rect generate_box{content.x, y, button_width, row_height};

    if (chrome_button(frame, widget_key("voice-generate"), generate_box,
                      engine::i18n::tr(engine::i18n::key::scriptVoiceGenerate),
                      alpha, false, false, can_generate)) {
        if (line != nullptr) {
            script_voice::generate(game, state.scene_index, state.line_index);
        }
    }

    y += row_height + 8.0f;

    if (chrome_button(
            frame, widget_key("voice-generate-all"),
            {content.x, y, button_width, row_height},

            engine::i18n::tr(engine::i18n::key::scriptVoiceGenerateAll), alpha,
            false, false, can_generate_all)) {
        script_voice::generate_all(game);
    }

    y += row_height + 8.0f;

    const bool can_import =
        has_line && !busy && line->voice.empty() && !line->voice_ready;

    if (chrome_button(frame, widget_key("voice-import"),
                      {content.x, y, button_width, row_height},

                      engine::i18n::tr(engine::i18n::key::scriptVoiceImport),
                      alpha, false, false, can_import)) {
        core::open_dialog(game, core::dialog_kind::ScriptVoice,
                          engine::i18n::key::filterAudio, "wav;mp3;ogg");
    }

    y += row_height + 8.0f;

    if (chrome_button(frame, widget_key("voice-delete"),
                      {content.x, y, button_width, row_height},

                      engine::i18n::tr(engine::i18n::key::scriptVoiceDelete),
                      alpha, false, false,
                      has_line && !busy && line->voice_ready &&
                          !line->voice.empty())) {
        if (line != nullptr) {
            script_voice::remove(game, state.scene_index, state.line_index);
        }
    }

    y += row_height + 8.0f;

    draw_voice_actions(game, frame, state, alpha, content, y, line);
}

} // namespace mano::game::ui::script_edit
