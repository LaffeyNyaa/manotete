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
#include "manotete/game/core/state.h"
#include "manotete/game/data/model.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/character_edit_layout.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/state.h"
#include "manotete/game/ui/thumbnail_reveal.h"

namespace manotete::game::ui {
namespace {
using engine::ui::color;
using engine::ui::frame_state;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::widget_id;
using engine::ui::widget_key;

constexpr float preview_height = 220.0F;
constexpr float expression_panel_width = 460.0F;
constexpr float checkbox_size = 24.0F;

void open_expression_modal(core::state &game, character_state &view,
                           bool is_new, std::size_t index) {
    core::character_editor_state &editor = game.character_editor;
    data::character *entry = editor::current_character(game);

    editor.expression_modal_open = true;
    editor.expression_is_new = is_new;
    editor.expression_index = index;
    editor.expression_name.at(0) = '\0';
    editor.expression_sprite.at(0) = '\0';
    editor.expression_non_humanoid = false;
    editor.message.at(0) = '\0';

    if (!is_new && entry != nullptr && index < entry->expressions.size()) {
        store_text(editor.expression_name, entry->expressions.at(index).name);

        store_text(editor.expression_sprite,
                   entry->expressions.at(index).sprite);

        editor.expression_non_humanoid =
            entry->expressions.at(index).non_humanoid;
    }

    view.gender_open = false;
    view.tts_open = false;
}

void close_expression_modal(core::state &game) {
    game.character_editor.expression_modal_open = false;
}

void apply_expression_modal(core::state &game) {
    core::character_editor_state &editor = game.character_editor;
    data::character *entry = editor::current_character(game);

    if (entry == nullptr) {
        return;
    }

    if (editor.expression_name.at(0) == '\0') {
        const std::string_view empty_text =
            engine::i18n::tr(engine::i18n::key::errNameEmpty);

        editor::set_message(editor.message.data(), empty_text);

        return;
    }

    if (editor.expression_sprite.at(0) == '\0') {
        const std::string_view sprite_hint =
            engine::i18n::tr(engine::i18n::key::hintImportSpriteFirst);

        editor::set_message(editor.message.data(), sprite_hint);

        return;
    }

    if (editor.expression_is_new) {
        data::expression &item = entry->expression_add(
            editor.expression_name.data(), editor.expression_sprite.data());

        item.non_humanoid = editor.expression_non_humanoid;
    } else if (editor.expression_index < entry->expressions.size()) {
        data::expression &item = entry->expressions.at(editor.expression_index);
        item.name = editor.expression_name.data();
        item.sprite = editor.expression_sprite.data();
        item.non_humanoid = editor.expression_non_humanoid;
    }

    std::ignore = game.data->character_save(*entry);
    close_expression_modal(game);
}
} // namespace

void draw_expression_modal(core::state &game, frame_state &frame, float opacity,
                           bool interactive) {
    core::character_editor_state &editor = game.character_editor;
    const bool has_message = editor.message.at(0) != '\0';

    const engine::ui::text_style message_style = engine::ui::make_text_style(
        engine::ui::theme::body_size, engine::ui::theme::body_text);

    const float message_line = frame.text->line_height(message_style);
    const float message_block = has_message ? body_gap + message_line : 0.0F;

    const float body_content = 8.0F + engine::ui::row_height + body_gap +
                               preview_height + body_gap +
                               engine::ui::row_height + body_gap +
                               engine::ui::row_height + message_block;

    const float height = dialog_content_top + body_content + message_gap +
                         engine::ui::theme::modal_footer_height +
                         dialog_padding + engine::ui::theme::stroke;

    const float alpha = engine::ui::modal_alpha(opacity);
    const bool ready = interactive && alpha >= 1.0F;

    const rect box =
        engine::ui::panel_box(frame, {
                                         .width = expression_panel_width,
                                         .height = height,
                                         .margin = page_padding_y,
                                     });

    const engine::ui::modal_scope guard{frame, alpha, !ready};

    const rect content =
        dialog_panel(frame, box,
                     engine::i18n::tr(editor.expression_is_new
                                          ? engine::i18n::key::expressionNew
                                          : engine::i18n::key::expressionEdit),
                     alpha);

    const float footer_top =
        content.bottom() - engine::ui::theme::modal_footer_height;

    const rect view{
        .x = content.x,
        .y = content.y,
        .w = content.w,
        .h = std::max(0.0F, footer_top - content.y),
    };

    const float offset = engine::ui::scroll_area(
        frame, widget_key("expression-scroll"), view, body_content);

    const float track_width =
        engine::ui::widget_detail::scroll_content_width(view, body_content);

    const rect track{
        .x = content.x,
        .y = content.y,
        .w = track_width,
        .h = view.h,
    };

    const float row_top = content.y + 8.0F - offset;
    const row_boxes row = split_row(track, row_top);

    field_label(frame, row.label,
                engine::i18n::tr(engine::i18n::key::expressionName), alpha);

    const widget_id name_id = widget_key("expression-name");

    text_field(frame, name_id, row.control, game.field_texts,
               editor.expression_name, editor.expression_name.size() - 1,
               alpha);

    const rect preview{
        .x = content.x,
        .y = row_top + engine::ui::row_height + body_gap,
        .w = track_width,
        .h = preview_height,
    };

    if (editor.expression_sprite.at(0) != '\0') {
        const engine::gpu::texture_id texture =
            editor::resolve_texture(game, editor.expression_sprite.data());

        if (texture != engine::gpu::texture_none) {
            const auto [image_width, image_height] =
                game.gpu->texture_size(texture);

            if (image_width > 0 && image_height > 0) {
                const float aspect = static_cast<float>(image_width) /
                                     static_cast<float>(image_height);

                const rect target = contain_box(preview, aspect);

                engine::ui::image_style style;
                style.cover = false;

                style.tint = color{
                    .r = 255,
                    .g = 255,
                    .b = 255,
                    .a = static_cast<std::uint8_t>(alpha * 255.0F),
                };

                frame.draw->image(texture, target, style, aspect);
            }
        }
    }

    const rect import_box{
        .x = content.x,
        .y = preview.bottom() + body_gap,
        .w = track_width,
        .h = engine::ui::row_height,
    };

    engine::ui::button_style import_style;
    import_style.alpha = alpha;

    if (engine::ui::button(
            frame, widget_key("expression-import"), import_box,
            engine::i18n::tr(engine::i18n::key::characterImportSprite),
            import_style)) {
        core::open_dialog(game, core::dialog_kind::CharacterSprite,
                          engine::i18n::key::filterImages, "jpg;jpeg;png;webp");
    }

    const float framing_top = import_box.bottom() + body_gap;
    const row_boxes framing_row = split_row(track, framing_top);

    field_label(
        frame, framing_row.label,
        engine::i18n::tr(engine::i18n::key::expressionNonHumanoidSprite),
        alpha);

    const widget_id framing_row_id = widget_key("expression-framing-row");

    if (engine::ui::pressable(frame, framing_row_id,
                              {
                                  .x = content.x,
                                  .y = framing_top,
                                  .w = track_width,
                                  .h = engine::ui::row_height,
                              },
                              frame.state(framing_row_id), true)) {
        editor.expression_non_humanoid = !editor.expression_non_humanoid;
    }

    const rect framing_box{
        .x = framing_row.control.x,
        .y = framing_top + ((engine::ui::row_height - checkbox_size) * 0.5F),
        .w = checkbox_size,
        .h = checkbox_size,
    };

    engine::ui::checkbox(frame, widget_key("expression-framing"), framing_box,
                         editor.expression_non_humanoid, true, alpha);

    if (has_message) {
        const rect message_box{
            .x = content.x,
            .y = framing_box.bottom() + body_gap,
            .w = track_width,
            .h = message_line,
        };

        label(frame, message_box, editor.message.data(), 18,
              engine::ui::theme::error.scaled_alpha(alpha));
    }

    engine::ui::scroll_area_end(
        frame, widget_key("expression-scroll"), view,
        {.content_height = body_content, .offset = offset}, alpha);

    const dialog_action action = dialog_footer(
        frame,
        {
            .x = content.x,
            .y = footer_top,
            .w = content.w,
            .h = engine::ui::theme::modal_footer_height,
        },
        {
            .confirm = engine::i18n::tr(engine::i18n::key::commonOk),
            .cancel = engine::i18n::tr(engine::i18n::key::commonCancel),
        },
        {.confirm_primary = false, .confirm_enabled = true, .opacity = alpha},
        widget_key("expressions-dialog-confirm"),
        widget_key("expressions-dialog-cancel"));

    if (!ready) {
        return;
    }

    if (dialog_confirmed(frame, action == dialog_action::Confirm)) {
        apply_expression_modal(game);
    } else if (dialog_cancelled(frame, action == dialog_action::Cancel)) {
        close_expression_modal(game);
    }
}

void draw_expressions(core::state &game, frame_state &frame,
                      character_state &view, data::character &entry,
                      const rect &content, const edit_metrics &metrics,
                      bool assets_ready) {
    section_title(frame, content, metrics.section_top,
                  engine::i18n::tr(engine::i18n::key::characterExpressions));

    const rect grid_area{
        .x = content.x,
        .y = metrics.grid_top,
        .w = content.w,
        .h = metrics.grid_height,
    };

    const float reveal = advance_thumbnail_reveal(frame, view.expressions_fade,
                                                  assets_ready, true);

    if (!assets_ready) {
        const float line = frame.text->line_height(engine::ui::make_text_style(
            engine::ui::theme::body_size, engine::ui::theme::body_text));

        label(frame,
              {
                  .x = grid_area.x + 24.0F,
                  .y = grid_area.y + 24.0F,
                  .w = grid_area.w - 48.0F,
                  .h = line,
              },
              engine::i18n::tr(engine::i18n::key::loadingTitle), 18,
              engine::ui::theme::secondary, text_align::Center);
    } else {
        std::vector<card_view> cards;
        cards.reserve(entry.expressions.size());

        std::ranges::transform(
            entry.expressions, std::back_inserter(cards),
            [&game](const data::expression &item) {
                const engine::gpu::texture_id texture =
                    item.sprite.empty()
                        ? engine::gpu::texture_none
                        : editor::resolve_texture(game, item.sprite);

                const auto [width, height] =
                    texture == engine::gpu::texture_none
                        ? std::pair{0, 0}
                        : game.gpu->texture_size(texture);

                card_view card;
                card.name = item.name;
                card.image = texture;

                card.image_aspect =
                    width > 0 && height > 0
                        ? static_cast<float>(width) / static_cast<float>(height)
                        : 1.0F;

                card.fit = card_fit::Contain;
                card.deletable = true;

                return card;
            });

        const card_grid_result result =
            draw_card_grid(frame, "expr-card", grid_area, cards,
                           engine::i18n::tr(engine::i18n::key::expressionNew),
                           default_card_grid_style, &view.expressions, reveal);

        if (result.moved_from.has_value() && result.moved_to.has_value()) {
            entry.expression_move(*result.moved_from, *result.moved_to);
            std::ignore = game.data->character_save(entry);
        }

        if (result.deleted.has_value()) {
            game.delete_confirm_open = true;
            game.delete_type = core::delete_kind::Expression;
            game.delete_index = *result.deleted;
        }

        if (result.plus_pressed) {
            open_expression_modal(game, view, true, 0);
        } else if (result.pressed.has_value()) {
            open_expression_modal(game, view, false, *result.pressed);
        }
    }
}
} // namespace manotete::game::ui
