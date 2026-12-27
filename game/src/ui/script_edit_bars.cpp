#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/script_bar_controls.h"
#include "manotete/game/ui/script_edit_chrome.h"
#include "manotete/game/ui/script_edit_panels.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using engine::ui::make_text_style;
using engine::ui::row_height;
} // namespace

void script_editor_host::draw_top_bar(frame &frame, script_state &state,
                                      float alpha) const {
    core::game &game = owner();
    using namespace manotete::game::ui::script_edit;
    const rect bar = editor_top_bar(frame);

    frame.surfaces().draw().fill(
        bar, engine::ui::theme::panel.with_alpha(0xE8).scaled_alpha(alpha));

    frame.surfaces().draw().fill(
        {.x = bar.x, .y = bar.bottom() - 1.0F, .w = bar.w, .h = 1.0F},
        engine::ui::theme::border.scaled_alpha(alpha));

    float right_edge = 0.0F;
    script_bar_controls::draw_back_and_title(game, frame, alpha, right_edge);

    text_style saved_style =
        make_text_style(engine::ui::theme::small_size,
                        engine::ui::theme::secondary.scaled_alpha(alpha),
                        text_align::Left, row_height);

    const std::string_view saved =
        engine::i18n::tr(engine::i18n::key::scriptSaved);

    const float saved_width =
        frame.surfaces().text().measure(saved, saved_style);

    const script_bar_controls::top_bar_layout layout =
        script_bar_controls::measure_top_bar(frame, game, state,
                                             {
                                                 .right_edge = right_edge,
                                                 .saved_width = saved_width,
                                                 .width = bar.w,
                                             });

    script_bar_controls::draw_top_buttons(game, frame, alpha, layout);

    saved_style.tint =
        engine::ui::theme::secondary.scaled_alpha(alpha * state.saved.current);

    frame.surfaces().text().draw(frame.surfaces().draw(), saved,
                                 {
                                     .x = layout.saved_left,
                                     .y = 14.0F,
                                     .w = layout.saved_width,
                                     .h = row_height,
                                 },
                                 saved_style);
}

void script_editor_host::draw_bars(frame &frame, script_state &state,
                                   float alpha) const {
    core::game &game = owner();
    using namespace manotete::game::ui::script_edit;
    const rect bar = editor_bars(frame);

    frame.surfaces().draw().fill(
        bar, engine::ui::theme::panel.with_alpha(0xE8).scaled_alpha(alpha));

    frame.surfaces().draw().fill(
        {.x = bar.x, .y = bar.bottom() - 1.0F, .w = bar.w, .h = 1.0F},
        engine::ui::theme::border.scaled_alpha(alpha));

    script_bar_controls::draw_bar_row(game, frame, state, alpha, bar.y + 8.0F,
                                      true);

    script_bar_controls::draw_bar_row(game, frame, state, alpha, bar.y + 56.0F,
                                      false);
}
} // namespace manotete::game::ui
