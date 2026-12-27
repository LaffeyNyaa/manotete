#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/surfaces.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/ui/input_block.h"
#include "manotete/game/ui/list_row.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screens.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/script_flow.h"
#include "manotete/game/ui/script_list_modals.h"
#include "manotete/game/ui/script_list_page.h"
#include "manotete/game/ui/script_modal.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using engine::ui::scroll_content_width;
using engine::ui::text_align;
namespace theme = engine::ui::theme;
} // namespace

void ui::script_editor_host::draw_script_list_rows(core::game &game,
                                                   frame &frame,
                                                   const rect &content) {
    auto &scripts = game.data()->scripts();

    if (scripts.empty()) {
        frame.surfaces().text().draw(
            frame.surfaces().draw(),
            engine::i18n::tr(engine::i18n::key::scriptListEmpty),
            {
                .x = content.x,
                .y = content.y,
                .w = content.w,
                .h = script_list_page::script_list_empty_line,
            },
            engine::ui::make_text_style(
                theme::body_size, theme::secondary, text_align::Left,
                script_list_page::script_list_empty_line));

        return;
    }

    const float step = script_list_page::script_list_row_height +
                       script_list_page::script_list_row_gap;

    const float content_height = (static_cast<float>(scripts.size()) * step) -
                                 script_list_page::script_list_row_gap;

    // The bar draws inside the region it scrolls, so a row card keeps its
    // right edge clear of it and its own name truncates to the same width.
    const float rows_width = scroll_content_width(content, content_height);

    const float offset = frame.scrolling().scroll_area(
        widget_key("script-rows"), content, content_height);

    for (std::size_t index = 0; index < scripts.size(); ++index) {
        const rect row{
            .x = content.x,
            .y = content.y + 1.0F - offset + (static_cast<float>(index) * step),
            .w = rows_width,
            .h = script_list_page::script_list_row_height,
        };

        if (row.bottom() < content.y || row.y > content.bottom()) {
            continue;
        }

        const bool selected = index == game.script_editor().script_index;

        if (script_list_page::draw_script_row(
                frame, widget_key("script-row", index), row,
                scripts.at(index).name, selected)) {
            game.script_editor().script_index = index;
        }
    }

    frame.scrolling().scroll_area_end(
        widget_key("script-rows"), content,
        {.content_height = content_height, .offset = offset});
}

void ui::script_editor_host::draw_script_list_modals(core::game &game,
                                                     frame &frame,
                                                     script_state &state) {
    game.script_ui().draw_delete(frame, state,
                                 !frame.focus().blocked() &&
                                     state.delete_modal.target > 0.0F);

    game.script_ui().draw_script_message(
        frame, !frame.focus().blocked() && state.message_modal.target > 0.0F);

    if (state.create_modal.alive()) {
        game.script_ui().draw_create(frame, state, state.create_modal.current,
                                     !frame.focus().blocked() &&
                                         state.create_modal.revealed());
    }

    if (state.rename_modal.alive()) {
        game.script_ui().draw_rename(frame, state, state.rename_modal.current,
                                     !frame.focus().blocked() &&
                                         state.rename_modal.revealed());
    }

    screen_helpers::advance_fade(frame, state.create_modal);
    screen_helpers::advance_fade(frame, state.rename_modal);
}

void ui::script_editor_host::draw_script_list() const {
    core::game &game = owner();
    frame &frame = game.ui()->frame();

    if (game.script_view() == nullptr) {
        game.script_view_slot() = std::make_unique<script_state>();
    }

    script_state &state = *game.script_view();

    const bool modal_open =
        state.delete_modal.alive() || state.message_modal.alive() ||
        state.create_modal.alive() || state.rename_modal.alive();

    if (!modal_open && frame.focus().interactive() &&
        screen_helpers::consume_escape(frame)) {
        (void)game.script_ui().escape();
    }

    frame.surfaces().draw().fill(frame.metrics().viewport(), theme::backdrop);

    std::optional<input_block> guard;

    if (modal_open) {
        guard.emplace(frame);
    }

    if (screen_helpers::page_header(
            frame, engine::i18n::tr(engine::i18n::key::scriptListTitle),
            true)) {
        (void)game.script_ui().escape();
    }

    rect panel = page_body(frame, script_list_page::script_list_panel_gap);

    panel.h -= script_list_page::script_list_actions_height +
               script_list_page::script_list_actions_gap;

    frame.surfaces().panel_surface(
        panel, {.face = theme::panel, .line = theme::border});

    draw_script_list_rows(
        game, frame, panel.inset(script_list_page::script_list_panel_padding));

    script_list_page::clamp_selection(game);
    script_list_page::draw_actions(game, frame, state);

    guard.reset();
    draw_script_list_modals(game, frame, state);
}
} // namespace manotete::game::ui
