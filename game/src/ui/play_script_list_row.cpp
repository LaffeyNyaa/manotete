#include "manotete/game/ui/play_script_list_row.h"

#include <algorithm>
#include <string_view>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/ui/play_shared.h"

namespace manotete::game::ui::detail {
namespace {
using engine::ui::text_align;
using engine::ui::text_style;
constexpr int script_status_size = 15;
} // namespace

bool play_script_list_row::draw(frame &frame, const widget_id &id,
                                const rect &box, const script_row_texts &texts,
                                bool enabled, bool selected, float opacity) {
    const std::string_view name = texts.name;
    const std::string_view status = texts.status;

    const bool pressed = play_shared_helpers::draw_row_face(
        frame, id, box, enabled, selected, opacity);

    const float blend = frame.state(id).select;

    const engine::ui::color name_tint =
        engine::ui::mix(engine::ui::theme::body_text,
                        engine::ui::theme::body_text_hover, blend)
            .scaled_alpha(opacity);

    const engine::ui::color status_tint =
        engine::ui::mix(engine::ui::theme::secondary,
                        engine::ui::theme::body_text, blend)
            .scaled_alpha(opacity);

    text_style name_style =
        engine::ui::make_text_style(engine::ui::theme::body_size, name_tint,
                                    text_align::Left, engine::ui::row_height);

    name_style.ellipsis = true;

    text_style status_style =
        engine::ui::make_text_style(script_status_size, status_tint,
                                    text_align::Right, engine::ui::row_height);

    status_style.ellipsis = true;

    const float status_width = std::min(
        box.w * 0.42F, frame.surfaces().text().measure(status, status_style));

    const float padding = engine::ui::theme::stroke + 12.0F;

    frame.surfaces().text().draw(
        frame.surfaces().draw(), name,
        {
            .x = box.x + padding,
            .y = box.y,
            .w = box.w - (padding * 2.0F) - status_width,
            .h = box.h,
        },
        name_style);

    frame.surfaces().text().draw(frame.surfaces().draw(), status,
                                 {
                                     .x = box.right() - padding - status_width,
                                     .y = box.y,
                                     .w = status_width,
                                     .h = box.h,
                                 },
                                 status_style);

    return pressed;
}
} // namespace manotete::game::ui::detail
