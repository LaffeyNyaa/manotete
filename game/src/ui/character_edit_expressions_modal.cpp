#include "manotete/game/ui/character_edit_expressions_modal.h"

#include <algorithm>
#include <cstdint>
#include <string_view>
#include <tuple>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/editor/editor_message_writer.h"
#include "manotete/game/ui/character_edit_layout.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/screen.h"

namespace manotete::game::ui {
namespace {
using engine::ui::color;
using engine::ui::text_align;
using engine::ui::widget_key;

constexpr float checkbox_size = 24.0F;
} // namespace

void character_edit_expressions_modal::open(core::game &game,
                                            character_state &view, bool is_new,
                                            std::size_t index) {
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

void character_edit_expressions_modal::close(core::game &game) {
    game.character_editor().expression_modal_open = false;
}

void character_edit_expressions_modal::apply(core::game &game) {
    core::character_editor_state &editor = game.character_editor();
    data::character *entry = game.current_character();

    if (entry == nullptr) {
        return;
    }

    if (editor.expression_name.at(0) == '\0') {
        const std::string_view empty_text =
            engine::i18n::tr(engine::i18n::key::errNameEmpty);

        editor::editor_message_writer{editor.message}.set(empty_text);

        return;
    }

    if (editor.expression_sprite.at(0) == '\0') {
        const std::string_view sprite_hint =
            engine::i18n::tr(engine::i18n::key::hintImportSpriteFirst);

        editor::editor_message_writer{editor.message}.set(sprite_hint);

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
    character_edit_expressions_modal::close(game);
}

character_edit_expressions_modal::expression_modal_layout
character_edit_expressions_modal::measure(const frame &frame,
                                          bool has_message) {
    character_edit_expressions_modal::expression_modal_layout metrics;

    const engine::ui::text_style message_style = engine::ui::make_text_style(
        engine::ui::theme::body_size, engine::ui::theme::body_text);

    metrics.message_line = frame.surfaces().text().line_height(message_style);

    const float message_block =
        has_message ? body_gap + metrics.message_line : 0.0F;

    const float body_content =
        8.0F + engine::ui::row_height + body_gap +
        character_edit_expressions_modal::expression_preview_height + body_gap +
        engine::ui::row_height + body_gap + engine::ui::row_height +
        message_block;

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

void character_edit_expressions_modal::draw_name_and_preview(
    core::game &game, frame &frame, const rect &content,
    const character_edit_expressions_modal::name_preview_row &row_geometry,
    float alpha, core::character_editor_state &editor) {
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
        .h = character_edit_expressions_modal::expression_preview_height,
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

void character_edit_expressions_modal::draw_controls(
    core::game &game, frame &frame, const rect &content, float track_width,
    float preview_bottom,
    const character_edit_expressions_modal::expression_modal_layout &metrics,
    float alpha, core::character_editor_state &editor) {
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

void character_edit_expressions_modal::draw_footer(frame &frame,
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
        character_edit_expressions_modal::apply(game);
    } else if (form_helpers::dialog_cancelled(
                   frame, action == dialog_action::Cancel)) {
        character_edit_expressions_modal::close(game);
    }
}
} // namespace manotete::game::ui
