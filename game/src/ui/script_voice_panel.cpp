#include "manotete/game/ui/script_voice_panel.h"

#include <algorithm>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/surfaces.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/script_edit_chrome.h"
#include "manotete/game/ui/script_edit_panels.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/script_voice_panel_internal_types.h"
#include "manotete/game/ui/script_voice_panel_view.h"
#include "manotete/game/ui/script_work_host.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
void script_work_host::draw_right_column(frame &frame, script_state &state,
                                         float alpha) const {
    core::game &game = owner();

    const rect panel = script_edit::editor_right_column(frame);

    frame.surfaces().panel_surface(
        panel,
        {
            .face = engine::ui::theme::panel.with_alpha(0xF0),
            .line = engine::ui::theme::border,
        },
        alpha);

    const rect view = panel.inset(engine::ui::theme::stroke);

    const script_edit::voice_bands bands =
        detail::script_voice_panel_view::bands(game);

    const float height = detail::script_voice_panel_view::content_height(bands);

    const float inner_width =
        engine::ui::widget_detail::scroll_content_width(view, height) -
        (script_edit::panel_padding_x * 2.0F);

    const rect content{
        .x = view.x + script_edit::panel_padding_x,
        .y = view.y + script_edit::panel_padding_y,
        .w = std::max(0.0F, inner_width),
        .h = 0.0F,
    };

    const float offset = frame.scrolling().scroll_area(
        widget_key(script_edit::right_scroll_name), view, height);

    data::script_line *line = game.script_ui().selected_line();

    float y = content.y - offset;

    script_edit::script_edit_chrome_helpers::chrome_section_title(
        frame,
        {
            .x = content.x,
            .y = y + script_edit::section_margin_top -
                 script_edit::section_glyph_offset,
            .w = content.w,
            .h = script_edit::section_height,
        },
        engine::i18n::tr(engine::i18n::key::scriptVoiceTitle), alpha);

    y += bands.header;

    detail::script_voice_panel_view::draw_online_rows(frame, game, alpha, state,
                                                      content, y);

    y += bands.online;

    frame.surfaces().text().draw(
        frame.surfaces().draw(),
        detail::script_voice_panel_view::speaker_language(game, line),
        {
            .x = content.x,
            .y = y,
            .w = content.w,
            .h = script_edit::language_line_height,
        },
        engine::ui::make_text_style(
            engine::ui::theme::body_size,
            engine::ui::theme::secondary.scaled_alpha(alpha),
            engine::ui::text_align::Left, script_edit::language_line_height));

    y += bands.language;

    if (bands.tone > 0.0F) {
        detail::script_voice_panel_view::draw_tone_row(game, frame, view, state,
                                                       line, content, y, alpha);

        y += bands.tone;
    } else {
        state.tone_open = false;
    }

    detail::script_voice_panel_view::draw_voice_buttons(
        game, frame, state, line, content, y, alpha);

    frame.scrolling().scroll_area_end(
        widget_key(script_edit::right_scroll_name), view,
        {.content_height = height, .offset = offset}, alpha);
}
} // namespace manotete::game::ui
