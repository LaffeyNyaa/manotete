#include <algorithm>

#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/surfaces.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/script_edit_columns_internal_types.h"
#include "manotete/game/ui/script_edit_panels.h"
#include "manotete/game/ui/script_edit_speaker_cards.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/script_props_column.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using detail::script_props_column;
using engine::ui::widget_key;
using engine::ui::widget_detail::scroll_content_width;
} // namespace

void script_editor_host::draw_left_column(frame &frame, script_state &state,
                                          float alpha) const {
    core::game &game = owner();
    using namespace manotete::game::ui::script_edit;
    const rect panel = editor_left_column(frame);

    frame.surfaces().panel_surface(
        panel,
        {
            .face = engine::ui::theme::panel.with_alpha(0xF0),
            .line = engine::ui::theme::border,
        },
        alpha);

    const rect view = panel.inset(engine::ui::theme::stroke);

    const float reserved = add_actor_band_height();

    const rect scroll_view{
        .x = view.x,
        .y = view.y,
        .w = view.w,
        .h = std::max(0.0F, view.h - reserved),
    };

    const float height =
        panel_padding_y + script_props_column::left_content_height(game);

    const float inner_width =
        scroll_content_width(scroll_view, height) - (panel_padding_x * 2.0F);

    const rect content{
        .x = scroll_view.x + panel_padding_x,
        .y = scroll_view.y + panel_padding_y,
        .w = std::max(0.0F, inner_width),
        .h = 0.0F,
    };

    const float offset = frame.scrolling().scroll_area(
        widget_key(left_scroll_name), scroll_view, height);

    float y = scroll_view.y + panel_padding_y - offset + props_margin_top;

    script_props_column::draw_props(game, frame, scroll_view, state, alpha,
                                    content, y);

    game.script_ui().draw_actors(frame, scroll_view, state, alpha, content, y);

    frame.scrolling().scroll_area_end(
        widget_key(left_scroll_name), scroll_view,
        {.content_height = height, .offset = offset}, alpha);

    game.script_ui().draw_add_actor(
        frame, state, alpha,
        {.x = content.x, .width = content.w, .bottom = view.bottom()});
}
} // namespace manotete::game::ui
