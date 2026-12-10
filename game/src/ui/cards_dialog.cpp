#include <cstddef>
#include <cstdio>
#include <string>
#include <string_view>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/state.h"
#include "manotete/game/data/model.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/screen.h"

namespace manotete::game::ui {

namespace {

using engine::ui::frame_state;
using engine::ui::rect;
using engine::ui::text_style;
using engine::ui::widget_key;

constexpr float dialog_panel_width = 460.0f;
constexpr float dialog_text_gap = 8.0f;
constexpr float dialog_footer_gap = 16.0f;

text_style dialog_text_style() {
    text_style style = engine::ui::make_text_style(
        18, engine::ui::theme::body_text, engine::ui::text_align::Left, 24.0f);

    style.wrap = true;

    return style;
}

float dialog_panel_height(frame_state &frame, std::string_view text) {
    const float inset = dialog_padding + engine::ui::theme::stroke;
    const float content_width = dialog_panel_width - inset * 2.0f;

    const float text_height =
        frame.text->measure_height(text, dialog_text_style(), content_width);

    return dialog_content_top + dialog_text_gap + text_height +
           dialog_footer_gap + engine::ui::theme::modal_footer_height + inset;
}

card_dialog_action draw_dialog(frame_state &frame, float opacity,
                               bool interactive, std::string_view title,
                               std::string_view text, std::string_view confirm,
                               bool cancel, bool confirm_primary) {
    const float height = dialog_panel_height(frame, text);

    const rect box{(frame.dp_width - dialog_panel_width) * 0.5f,
                   (frame.dp_height - height) * 0.5f, dialog_panel_width,
                   height};

    const engine::ui::modal_scope guard{frame, opacity, !interactive};

    const rect content = dialog_panel(frame, box, title, opacity);
    text_style style = dialog_text_style();

    style.tint = style.tint.scaled_alpha(opacity);

    const float text_height =
        frame.text->measure_height(text, style, content.w);

    frame.text->draw(
        *frame.draw, text,
        {content.x, content.y + dialog_text_gap, content.w, text_height},

        style);

    const rect footer{content.x,
                      content.y + dialog_text_gap + text_height +
                          dialog_footer_gap,
                      content.w, engine::ui::theme::modal_footer_height};

    if (!cancel) {
        engine::ui::button_style primary;
        primary.primary = confirm_primary;
        primary.alpha = opacity;

        const bool pressed =
            engine::ui::button(frame, widget_key("panel-dialog-confirm"),
                               footer, confirm, primary);

        if (interactive && enter_pressed(frame)) {
            return card_dialog_action::Confirm;
        }

        if (interactive && escape_pressed(frame)) {
            return card_dialog_action::Cancel;
        }

        return pressed ? card_dialog_action::Confirm : card_dialog_action::None;
    }

    const dialog_action action = dialog_footer(
        frame, footer, confirm,
        engine::i18n::tr(engine::i18n::key::commonCancel), confirm_primary,
        true, opacity, widget_key("panel-dialog-confirm"),
        widget_key("panel-dialog-cancel"));

    if (interactive && enter_pressed(frame)) {
        return card_dialog_action::Confirm;
    }

    if (interactive && escape_pressed(frame)) {
        return card_dialog_action::Cancel;
    }

    switch (action) {
    case dialog_action::Confirm:
        return card_dialog_action::Confirm;
    case dialog_action::Cancel:
        return card_dialog_action::Cancel;
    case dialog_action::None:
        break;
    }

    return card_dialog_action::None;
}

} // namespace

card_dialog_action draw_delete_modal(frame_state &frame, float opacity,
                                     bool interactive, std::string_view text) {
    return draw_dialog(frame, opacity, interactive,
                       engine::i18n::tr(engine::i18n::key::dialogDeleteTitle),
                       text, engine::i18n::tr(engine::i18n::key::commonDelete),
                       true, true);
}

card_dialog_action draw_package_modal(frame_state &frame, float opacity,
                                      bool interactive, std::string_view title,
                                      std::string_view text,
                                      std::string_view confirm, bool cancel) {
    return draw_dialog(frame, opacity, interactive, title, text, confirm,
                       cancel, cancel);
}

card_dialog_action draw_message_modal(frame_state &frame, float opacity,
                                      bool interactive, std::string_view title,
                                      std::string_view text) {
    return draw_dialog(frame, opacity, interactive, title, text,
                       engine::i18n::tr(engine::i18n::key::commonOk), false,
                       false);
}

std::string delete_confirm_text(core::state &game) {
    const char *name = nullptr;
    const char *format = nullptr;

    switch (game.delete_type) {
    case core::delete_kind::Character:
        if (game.delete_index < game.data->characters().size()) {
            name = game.data->characters()[game.delete_index].name.c_str();

            format = engine::i18n::tr(engine::i18n::key::dialogDeleteCharacter)
                         .data();
        }

        break;
    case core::delete_kind::Map:
        if (game.delete_index < game.data->maps().size()) {
            name = game.data->maps()[game.delete_index].name.c_str();

            format =
                engine::i18n::tr(engine::i18n::key::dialogDeleteMap).data();
        }

        break;

    case core::delete_kind::Expression: {
        const data::character *entry = editor::current_character(game);

        if (entry != nullptr && game.delete_index < entry->expressions.size()) {
            name = entry->expressions[game.delete_index].name.c_str();

            format = engine::i18n::tr(engine::i18n::key::dialogDeleteExpression)
                         .data();
        }

        break;
    }

    case core::delete_kind::Scene: {
        const data::map *entry = editor::current_map(game);

        if (entry != nullptr && game.delete_index < entry->scenes.size()) {
            name = entry->scenes[game.delete_index].name.c_str();

            format =
                engine::i18n::tr(engine::i18n::key::dialogDeleteScene).data();
        }

        break;
    }
    case core::delete_kind::None:
        break;
    }

    if (name == nullptr || format == nullptr) {
        return {};
    }

    char buffer[data::name_capacity + 128];
    std::snprintf(buffer, sizeof(buffer), format, name);

    return buffer;
}

} // namespace manotete::game::ui
