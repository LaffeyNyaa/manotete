#include "manotete/game/ui/map_edit_meta.h"

#include <string_view>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/surfaces.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/ui/editor_host.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/map_edit_layout.h"
#include "manotete/game/ui/map_edit_meta_fields.h"
#include "manotete/game/ui/map_edit_meta_internal_types.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using detail::map_edit_meta_fields;
using engine::ui::frame;
using engine::ui::rect;
using engine::ui::text_style;
using engine::ui::widget_key;
} // namespace

void ui::editor_host::draw_meta(frame &frame, map_state &view,
                                core::map_editor_state &editor,
                                const map_layout &layout, data::map &map_data,
                                bool assets_ready) const {
    core::game &game = owner();
    const std::string_view message{editor.message.data()};

    const auto muted_height_for = [&](float width) {
        if (!map_data.scenes.empty()) {
            return 0.0F;
        }

        text_style style = engine::ui::make_text_style(
            engine::ui::theme::body_size, engine::ui::theme::secondary);

        style.wrap = true;

        return frame.surfaces().text().measure_height(
            engine::i18n::tr(engine::i18n::key::mapNoScenes), style, width);
    };

    // The column reclaims the scrollbar gutter whenever no bar stands in it,
    // and gives it back once the first measurement proves the rows overflow.
    rect area{
        .x = layout.meta_content.x,
        .y = layout.meta_content.y,
        .w = layout.meta_content.w + engine::ui::widget_detail::scroll_gutter,
        .h = layout.meta_content.h,
    };

    float muted_height = muted_height_for(area.w);

    meta_heights heights = map_edit_meta_fields::measure_meta(
        frame, map_data, message, area, muted_height);

    if (engine::ui::widget_detail::scrolls(layout.meta_scroll,
                                           heights.content_height)) {
        area.w = layout.meta_content.w;
        muted_height = muted_height_for(area.w);

        heights = map_edit_meta_fields::measure_meta(frame, map_data, message,
                                                     area, muted_height);
    }

    frame.surfaces().panel_surface(
        layout.meta, {.face = canvas_face, .line = engine::ui::theme::border});

    const float offset = frame.scrolling().scroll_area(
        widget_key("map-meta"), layout.meta_scroll, heights.content_height);

    const float top = area.y - offset;

    map_edit_meta_fields::draw_name_field(game, frame, view, map_data, area,
                                          top);

    map_edit_meta_fields::draw_thumb_block(game, frame, view, map_data, area,
                                           top, assets_ready);

    map_edit_meta_fields::draw_music_block(frame, editor, area, top);

    panel_block covered(frame);

    map_edit_meta_fields::draw_spawn_block(game, frame, view, map_data, covered,
                                           area, top, muted_height);

    map_edit_meta_fields::draw_background_block(
        game, frame, view, map_data, area, top, heights.background_top,
        heights.background_box_height);

    const std::string_view shown_message{editor.message.data()};

    if (!shown_message.empty()) {
        text_style message_style = engine::ui::make_text_style(
            engine::ui::theme::body_size, engine::ui::theme::secondary);

        message_style.wrap = true;

        frame.surfaces().text().draw(frame.surfaces().draw(), shown_message,
                                     {
                                         .x = area.x,
                                         .y = top + heights.message_top,
                                         .w = area.w,
                                         .h = heights.message_height,
                                     },
                                     message_style);
    }

    frame.scrolling().scroll_area_end(
        widget_key("map-meta"), layout.meta_scroll,
        {.content_height = heights.content_height, .offset = offset});
}
} // namespace manotete::game::ui
