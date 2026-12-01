#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "mano/engine/gpu/renderer.h"
#include "mano/engine/i18n/locale.h"
#include "mano/engine/ui/frame.h"
#include "mano/engine/ui/text_engine.h"
#include "mano/engine/ui/theme.h"
#include "mano/engine/ui/types.h"
#include "mano/engine/ui/widgets.h"

#include "mano/game/core/state.h"
#include "mano/game/data/model.h"
#include "mano/game/editor/editor.h"
#include "mano/game/ui/cards.h"
#include "mano/game/ui/form.h"
#include "mano/game/ui/screen.h"
#include "mano/game/ui/state.h"

#include "character_edit_shared.h"

namespace mano::game::ui {

namespace {

using engine::ui::color;
using engine::ui::frame_state;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::text_style;
using engine::ui::widget_id;
using engine::ui::widget_key;

constexpr float preview_width = 420.0f;
constexpr float preview_height = 220.0f;
constexpr float expression_panel_width = 460.0f;

void open_expression_modal(core::state &game, character_state &view,
                           bool is_new, std::size_t index) {
    core::character_editor_state &editor = game.character_editor;
    data::character *entry = editor::current_character(game);

    editor.expression_modal_open = true;
    editor.expression_is_new = is_new;
    editor.expression_index = index;
    editor.expression_name[0] = '\0';
    editor.expression_sprite[0] = '\0';
    editor.message[0] = '\0';

    if (!is_new && entry != nullptr && index < entry->expressions.size()) {
        store_text(editor.expression_name.data(), editor.expression_name.size(),
                   entry->expressions[index].name);

        store_text(editor.expression_sprite.data(),
                   editor.expression_sprite.size(),
                   entry->expressions[index].sprite);
    }

    view.gender_open = false;
    view.tts_open = false;
}

void close_expression_modal(core::state &game) {
    game.character_editor.expression_modal_open = false;
}

/** Stores the expression form into the character and closes the modal. */
void apply_expression_modal(core::state &game) {
    core::character_editor_state &editor = game.character_editor;
    data::character *entry = editor::current_character(game);

    if (entry == nullptr) {
        return;
    }

    if (editor.expression_name[0] == '\0') {
        editor::set_message(
            editor.message.data(),
            engine::i18n::tr(engine::i18n::key::errNameEmpty).data());

        return;
    }

    if (editor.expression_sprite[0] == '\0') {
        editor::set_message(
            editor.message.data(),
            engine::i18n::tr(engine::i18n::key::hintImportSpriteFirst).data());

        return;
    }

    if (editor.expression_is_new) {
        entry->expression_add(editor.expression_name.data(),
                              editor.expression_sprite.data());
    } else if (editor.expression_index < entry->expressions.size()) {
        data::expression &item = entry->expressions[editor.expression_index];
        item.name = editor.expression_name.data();
        item.sprite = editor.expression_sprite.data();
    }

    save_character(game, *entry);
    close_expression_modal(game);
}

/** The box an image of `aspect` takes inside `fit`, centered in `center`. */
rect fitted_image(const rect &fit, const rect &center, float aspect) {
    if (aspect <= 0.0f) {
        return {};
    }

    const float scale = std::min(fit.w / aspect, fit.h);
    const float width = std::max(1.0f, std::floor(aspect * scale));
    const float height = std::max(1.0f, std::floor(scale));

    return {center.x + (center.w - width) * 0.5f,
            center.y + (center.h - height) * 0.5f, width, height};
}

} // namespace

void draw_expression_modal(core::state &game, frame_state &frame, float opacity,
                           bool interactive) {
    core::character_editor_state &editor = game.character_editor;
    const bool has_message = editor.message[0] != '\0';

    text_style message_style;
    message_style.size = 18;
    const float message_line = frame.text->line_height(message_style);
    const float message_block = has_message ? body_gap + message_line : 0.0f;

    const float body = 8.0f + engine::ui::row_height + body_gap +
                       preview_height + body_gap + engine::ui::row_height +
                       message_block + message_gap + dialog_footer_height;

    const float height =
        59.0f + body + dialog_padding + engine::ui::theme::stroke;

    const float alpha = std::clamp(opacity, 0.0f, 1.0f);
    const bool ready = interactive && alpha >= 1.0f;

    const rect box{(frame.dp_width - expression_panel_width) * 0.5f,
                   (frame.dp_height - height) * 0.5f, expression_panel_width,
                   height};

    engine::ui::modal_backdrop(frame, alpha);

    std::optional<input_block> guard;

    if (!ready) {
        guard.emplace(frame);
    }

    const rect content =
        dialog_panel(frame, box,
                     engine::i18n::tr(editor.expression_is_new
                                          ? engine::i18n::key::expressionNew
                                          : engine::i18n::key::expressionEdit),
                     alpha);

    const float row_top = content.y + 8.0f;
    const row_boxes row = split_row(content, row_top);

    field_label(frame, row.label,
                engine::i18n::tr(engine::i18n::key::expressionName), alpha);

    const widget_id name_id = widget_key("expression-name");

    text_field(frame, name_id, row.control, editor.expression_name,
               editor.expression_name.size() - 1, alpha);

    const rect preview{content.x, row_top + engine::ui::row_height + body_gap,
                       content.w, preview_height};

    if (editor.expression_sprite[0] != '\0') {
        const engine::gpu::texture_id texture =
            editor::resolve_texture(game, editor.expression_sprite.data());

        if (texture != engine::gpu::texture_none) {
            const auto [image_width, image_height] =
                game.gpu->texture_size(texture);

            if (image_width > 0 && image_height > 0) {
                const float aspect = static_cast<float>(image_width) /
                                     static_cast<float>(image_height);

                const rect target = fitted_image(
                    {content.x, preview.y, preview_width, preview_height},

                    preview, aspect);

                engine::ui::image_style style;
                style.cover = false;

                style.tint = color{255, 255, 255,
                                   static_cast<std::uint8_t>(alpha * 255.0f)};

                frame.draw->image(texture, target, style, aspect);
            }
        }
    }

    const rect import_box{content.x, preview.bottom() + body_gap, content.w,
                          engine::ui::row_height};

    engine::ui::button_style import_style;
    import_style.alpha = alpha;

    if (engine::ui::button(
            frame, widget_key("expression-import"), import_box,
            engine::i18n::tr(engine::i18n::key::characterImportSprite),
            import_style)) {
        core::open_dialog(game, core::dialog_kind::CharacterSprite,
                          engine::i18n::key::filterImages, "jpg;jpeg;png;webp");
    }

    float footer_top = import_box.bottom() + message_gap;

    if (has_message) {
        const rect message_box{content.x, import_box.bottom() + body_gap,
                               content.w, message_line};

        label(frame, message_box, editor.message.data(), 18,
              engine::ui::theme::error.scaled_alpha(alpha));

        footer_top = message_box.bottom() + message_gap;
    }

    const dialog_action action = dialog_footer(
        frame, {content.x, footer_top, content.w, dialog_footer_height},

        engine::i18n::tr(engine::i18n::key::commonOk),
        engine::i18n::tr(engine::i18n::key::commonCancel), false, true, alpha,
        widget_key("expressions-dialog-confirm"),
        widget_key("expressions-dialog-cancel"));

    if (!ready) {
        return;
    }

    if (action == dialog_action::Confirm || enter_pressed(frame)) {
        apply_expression_modal(game);
    } else if (action == dialog_action::Cancel || escape_pressed(frame)) {
        close_expression_modal(game);
    }
}

void draw_expressions(core::state &game, frame_state &frame,
                      character_state &view, data::character &entry,
                      const rect &content, const edit_metrics &metrics,
                      bool assets_ready) {
    section_title(frame, content, metrics.section_top,
                  engine::i18n::tr(engine::i18n::key::characterExpressions));

    const rect grid_area{content.x, metrics.grid_top, content.w,
                         metrics.grid_height};

    if (!assets_ready) {
        view.expressions_fade.current = 0.0f;
        view.expressions_fade.target = 0.0f;
    } else {
        view.expressions_fade.target = 1.0f;
    }

    advance_fade(frame, view.expressions_fade);

    if (!assets_ready) {
        text_style style;
        style.size = 18;
        const float line = frame.text->line_height(style);

        label(frame,

              {grid_area.x + 24.0f, grid_area.y + 24.0f, grid_area.w - 48.0f,
               line},

              engine::i18n::tr(engine::i18n::key::loadingTitle), 18,
              engine::ui::theme::secondary, text_align::Center);
    } else {
        std::vector<card_view> cards;
        cards.reserve(entry.expressions.size());

        for (const data::expression &item : entry.expressions) {
            const engine::gpu::texture_id texture =
                item.sprite.empty()
                    ? engine::gpu::texture_none
                    : editor::resolve_texture(game, item.sprite.c_str());

            const auto [width, height] = texture == engine::gpu::texture_none
                                             ? std::pair{0, 0}

                                             : game.gpu->texture_size(texture);

            card_view card;
            card.name = item.name;
            card.image = texture;

            card.image_aspect =
                width > 0 && height > 0
                    ? static_cast<float>(width) / static_cast<float>(height)
                    : 1.0f;

            card.fit = card_fit::Contain;
            card.deletable = true;
            cards.push_back(card);
        }

        const card_grid_result result = draw_card_grid(
            frame, "expr-card", grid_area, cards,
            engine::i18n::tr(engine::i18n::key::expressionNew), {},

            &view.expressions, view.expressions_fade.current);

        if (result.moved_from != no_card && result.moved_to != no_card) {
            entry.expression_move(result.moved_from, result.moved_to);
            save_character(game, entry);
        }

        if (result.deleted != no_card) {
            game.delete_confirm_open = true;
            game.delete_type = core::delete_kind::Expression;
            game.delete_index = result.deleted;
        }

        if (result.plus_pressed) {
            open_expression_modal(game, view, true, 0);
        } else if (result.pressed != no_card) {
            open_expression_modal(game, view, false, result.pressed);
        }
    }
}

} // namespace mano::game::ui
