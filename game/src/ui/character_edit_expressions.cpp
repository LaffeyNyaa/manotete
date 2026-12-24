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
/// Pure measurements of the expression modal, shared by its draw passes.
struct expression_modal_layout {
    float message_line = 0.0F;
    float alpha = 0.0F;
    modal_list_layout list;
};

/// The name row and preview anchor of the expression editor, bundled so the
/// two adjacent floats cannot trade places at a call site.
struct name_preview_row {
    float track_width;
    float row_top;
};

/// State-mutating UI helpers for the character edit expressions module.
struct character_edit_expressions_local {
    static expression_modal_layout measure(const frame &frame,
                                           bool has_message);

    static void draw_name_and_preview(core::game &game, frame &frame,
                                      const rect &content,
                                      const name_preview_row &row, float alpha,
                                      core::character_editor_state &editor);

    static void draw_controls(core::game &game, frame &frame,
                              const rect &content, float track_width,
                              float preview_bottom,
                              const expression_modal_layout &metrics,
                              float alpha,
                              core::character_editor_state &editor);

    static void draw_footer(frame &frame, core::game &game, const rect &content,
                            float footer_top, float alpha, bool ready);

    static void open_expression_modal(core::game &game, character_state &view,
                                      bool is_new, std::size_t index);

    static void close_expression_modal(core::game &game);
    static void apply_expression_modal(core::game &game);
};
} // namespace
} // namespace manotete::game::ui

namespace manotete::game::ui {
namespace {
using engine::ui::color;
using engine::ui::frame;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::widget_id;
using engine::ui::widget_key;

constexpr float preview_height = 220.0F;
constexpr float expression_panel_width = 460.0F;
constexpr float checkbox_size = 24.0F;

void character_edit_expressions_local::open_expression_modal(
    core::game &game, character_state &view, bool is_new, std::size_t index) {
    core::character_editor_state &editor = game.character_editor();
    data::character *entry = game.current_character();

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

void character_edit_expressions_local::close_expression_modal(
    core::game &game) {
    game.character_editor().expression_modal_open = false;
}

void character_edit_expressions_local::apply_expression_modal(
    core::game &game) {
    core::character_editor_state &editor = game.character_editor();
    data::character *entry = game.current_character();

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

    std::ignore = game.data()->character_save(*entry);
    character_edit_expressions_local::close_expression_modal(game);
}

expression_modal_layout
character_edit_expressions_local::measure(const frame &frame,
                                          bool has_message) {
    expression_modal_layout metrics;

    const engine::ui::text_style message_style = engine::ui::make_text_style(
        engine::ui::theme::body_size, engine::ui::theme::body_text);

    metrics.message_line = frame.surfaces().text().line_height(message_style);

    const float message_block =
        has_message ? body_gap + metrics.message_line : 0.0F;

    const float body_content = 8.0F + engine::ui::row_height + body_gap +
                               preview_height + body_gap +
                               engine::ui::row_height + body_gap +
                               engine::ui::row_height + message_block;

    metrics.list = list_layout({
        .dialog_overhead =
            dialog_content_top + dialog_padding + engine::ui::theme::stroke,
        .fixed_body = message_gap + engine::ui::theme::modal_footer_height,
        .rows_height = body_content,
        .footer_gap = message_gap,
        .clamp_to_viewport = false,
    });

    return metrics;
}

void character_edit_expressions_local::draw_name_and_preview(
    core::game &game, frame &frame, const rect &content,
    const name_preview_row &row_geometry, float alpha,
    core::character_editor_state &editor) {
    const float track_width = row_geometry.track_width;
    const float row_top = row_geometry.row_top;

    const row_boxes row = split_row(
        {.x = content.x, .y = content.y, .w = track_width, .h = content.h},
        row_top);

    screen_helpers::field_label(
        frame, row.label, engine::i18n::tr(engine::i18n::key::expressionName),
        alpha);

    screen_helpers::text_field(
        frame, widget_key("expression-name"), row.control, game.field_texts(),
        editor.expression_name, editor.expression_name.size() - 1, alpha);

    const rect preview{
        .x = content.x,
        .y = row_top + engine::ui::row_height + body_gap,
        .w = track_width,
        .h = preview_height,
    };

    if (editor.expression_sprite.at(0) == '\0') {
        return;
    }

    const engine::gpu::texture_id texture =
        game.resolve_texture(editor.expression_sprite.data());

    if (texture == engine::gpu::texture_none) {
        return;
    }

    const auto [image_width, image_height] = game.gpu()->texture_size(texture);

    if (image_width <= 0 || image_height <= 0) {
        return;
    }

    const float aspect =
        static_cast<float>(image_width) / static_cast<float>(image_height);

    const rect target = contain_box(preview, aspect);
    engine::ui::image_style style;
    style.cover = false;

    style.tint = color{
        .r = 255,
        .g = 255,
        .b = 255,
        .a = static_cast<std::uint8_t>(alpha * 255.0F),
    };

    frame.surfaces().draw().image(texture, target, style, aspect);
}

void character_edit_expressions_local::draw_controls(
    core::game &game, frame &frame, const rect &content, float track_width,
    float preview_bottom, const expression_modal_layout &metrics, float alpha,
    core::character_editor_state &editor) {
    const rect track{
        .x = content.x,
        .y = content.y,
        .w = track_width,
        .h = content.h,
    };

    const rect import_box{
        .x = content.x,
        .y = preview_bottom + body_gap,
        .w = track_width,
        .h = engine::ui::row_height,
    };

    engine::ui::button_style import_style;
    import_style.alpha = alpha;

    if (frame.buttons().button(
            widget_key("expression-import"), import_box,
            engine::i18n::tr(engine::i18n::key::characterImportSprite),
            import_style)) {
        game.open_dialog(core::dialog_kind::CharacterSprite,
                         engine::i18n::key::filterImages, "jpg;jpeg;png;webp");
    }

    const float framing_top = import_box.bottom() + body_gap;

    if (form_helpers::toggle_row(
            frame, split_row(track, framing_top),
            {
                .row_id = widget_key("expression-framing-row"),
                .box_id = widget_key("expression-framing"),
                .label = engine::i18n::tr(
                    engine::i18n::key::expressionNonHumanoidSprite),
                .value = editor.expression_non_humanoid,
                .opacity = alpha,
            })) {
        editor.expression_non_humanoid = !editor.expression_non_humanoid;
    }

    const float message_top =
        framing_top + ((engine::ui::row_height + checkbox_size) * 0.5F) +
        body_gap;

    if (editor.message.at(0) != '\0') {
        const rect message_box{
            .x = content.x,
            .y = message_top,
            .w = track_width,
            .h = metrics.message_line,
        };

        screen_helpers::label(frame, message_box, editor.message.data(), 18,
                              engine::ui::theme::error.scaled_alpha(alpha));
    }
}

void character_edit_expressions_local::draw_footer(frame &frame,
                                                   core::game &game,
                                                   const rect &content,
                                                   float footer_top,
                                                   float alpha, bool ready) {
    const dialog_action action = form_helpers::dialog_footer(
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

    if (form_helpers::dialog_confirmed(frame,
                                       action == dialog_action::Confirm)) {
        character_edit_expressions_local::apply_expression_modal(game);
    } else if (form_helpers::dialog_cancelled(
                   frame, action == dialog_action::Cancel)) {
        character_edit_expressions_local::close_expression_modal(game);
    }
}
} // namespace

void ui::editor_host::draw_expression_modal(frame &frame, float opacity,
                                            bool interactive) const {
    core::game &game = owner();
    core::character_editor_state &editor = game.character_editor();

    const expression_modal_layout metrics =
        character_edit_expressions_local::measure(frame,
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

    character_edit_expressions_local::draw_name_and_preview(
        game, frame, content, {.track_width = track_width, .row_top = row_top},
        alpha, editor);

    const rect preview{
        .x = content.x,
        .y = row_top + engine::ui::row_height + body_gap,
        .w = track_width,
        .h = preview_height,
    };

    character_edit_expressions_local::draw_controls(
        game, frame, content, track_width, preview.bottom(), metrics, alpha,
        editor);

    frame.scrolling().scroll_area_end(
        widget_key("expression-scroll"), view,
        {.content_height = metrics.list.list_height, .offset = offset}, alpha);

    character_edit_expressions_local::draw_footer(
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
            character_edit_expressions_local::open_expression_modal(game, view,
                                                                    true, 0);
        } else if (result.pressed.has_value()) {
            character_edit_expressions_local::open_expression_modal(
                game, view, false, *result.pressed);
        }
    }
}
} // namespace manotete::game::ui
