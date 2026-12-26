#include "manotete/game/ui/character_edit_expressions.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/character_edit_expressions_internal_types.h"
#include "manotete/game/ui/character_edit_expressions_modal.h"
#include "manotete/game/ui/character_edit_layout.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/editor_host.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/modal_metrics.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/state.h"
#include "manotete/game/ui/thumbnail_reveal.h"

namespace manotete::game::ui {
namespace {
using detail::character_edit_expressions_modal;
using engine::ui::color;
using engine::ui::frame;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::widget_id;
using engine::ui::widget_key;
} // namespace

void ui::editor_host::draw_expression_modal(frame &frame, float opacity,
                                            bool interactive) const {
    core::game &game = owner();
    core::character_editor_state &editor = game.character_editor();

    const expression_modal_layout metrics =
        character_edit_expressions_modal::measure(frame,
                                                  editor.message.at(0) != '\0');

    const float alpha = engine::ui::modal_alpha(opacity);

    const dialog_window shell(
        frame,
        {
            .width = expression_panel_width,
            .height = metrics.list.height,
            .margin = page_padding_y,
        },
        engine::i18n::tr(editor.expression_is_new
                             ? engine::i18n::key::expressionNew
                             : engine::i18n::key::expressionEdit),
        opacity, interactive && alpha >= 1.0F);

    const rect content = shell.content();
    const float footer_top = content.y + metrics.list.footer_top;

    const rect view{
        .x = content.x,
        .y = content.y,
        .w = content.w,
        .h = std::max(0.0F, footer_top - content.y),
    };

    const float offset = frame.scrolling().scroll_area(
        widget_key("expression-scroll"), view, metrics.list.list_height);

    const float track_width = engine::ui::widget_detail::scroll_content_width(
        view, metrics.list.list_height);

    const float row_top = content.y + 8.0F - offset;

    character_edit_expressions_modal::draw_name_and_preview(
        game, frame, content, {.track_width = track_width, .row_top = row_top},
        alpha, editor);

    const rect preview{
        .x = content.x,
        .y = row_top + engine::ui::row_height + body_gap,
        .w = track_width,
        .h = expression_preview_height,
    };

    character_edit_expressions_modal::draw_controls(
        game, frame, content, track_width, preview.bottom(), metrics, alpha,
        editor);

    frame.scrolling().scroll_area_end(
        widget_key("expression-scroll"), view,
        {.content_height = metrics.list.list_height, .offset = offset}, alpha);

    character_edit_expressions_modal::draw_footer(
        frame, game, content, footer_top, alpha, shell.ready());
}

void ui::editor_host::draw_expressions(frame &frame, character_state &view,
                                       data::character &entry,
                                       const rect &content,
                                       const edit_metrics &metrics,
                                       bool assets_ready) const {
    core::game &game = owner();

    form_helpers::section_title(
        frame, content, metrics.section_top,
        engine::i18n::tr(engine::i18n::key::characterExpressions));

    const rect grid_area{
        .x = content.x,
        .y = metrics.grid_top,
        .w = content.w,
        .h = metrics.grid_height,
    };

    const float reveal = thumbnail_reveal_helpers::advance_thumbnail_reveal(
        frame, view.expressions_fade, assets_ready, true);

    if (!assets_ready) {
        const float line =
            frame.surfaces().text().line_height(engine::ui::make_text_style(
                engine::ui::theme::body_size, engine::ui::theme::body_text));

        screen_helpers::label(frame,
                              {
                                  .x = grid_area.x + 24.0F,
                                  .y = grid_area.y + 24.0F,
                                  .w = grid_area.w - 48.0F,
                                  .h = line,
                              },
                              engine::i18n::tr(engine::i18n::key::loadingTitle),
                              18, engine::ui::theme::secondary,
                              text_align::Center);
    } else {
        std::vector<card_view> cards;
        cards.reserve(entry.expressions.size());

        std::ranges::transform(entry.expressions, std::back_inserter(cards),
                               [&game](const data::expression &item) {
                                   const engine::gpu::texture_id texture =
                                       item.sprite.empty()
                                           ? engine::gpu::texture_none
                                           : game.resolve_texture(item.sprite);

                                   const auto [width, height] =
                                       texture == engine::gpu::texture_none
                                           ? std::pair{0, 0}
                                           : game.gpu()->texture_size(texture);

                                   card_view card;
                                   card.name = item.name;
                                   card.image = texture;

                                   card.image_aspect =
                                       width > 0 && height > 0
                                           ? static_cast<float>(width) /
                                                 static_cast<float>(height)
                                           : 1.0F;

                                   card.fit = card_fit::Contain;
                                   card.deletable = true;

                                   return card;
                               });

        const card_grid_result result = cards_helpers::draw_card_grid(
            frame, "expr-card", grid_area, cards,
            engine::i18n::tr(engine::i18n::key::expressionNew),
            default_card_grid_style, &view.expressions, reveal);

        if (result.moved_from.has_value() && result.moved_to.has_value()) {
            entry.expression_move(*result.moved_from, *result.moved_to);
            std::ignore = game.data()->character_save(entry);
        }

        if (result.deleted.has_value()) {
            game.delete_confirm_open() = true;
            game.delete_type() = core::delete_kind::Expression;
            game.delete_index() = *result.deleted;
        }

        if (result.plus_pressed) {
            character_edit_expressions_modal::open(game, view, true, 0);
        } else if (result.pressed.has_value()) {
            character_edit_expressions_modal::open(game, view, false,
                                                   *result.pressed);
        }
    }
}
} // namespace manotete::game::ui
