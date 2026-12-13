#include <cstddef>
#include <optional>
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
    const float content_width = dialog_panel_width - (inset * 2.0f);

    const float text_height =
        frame.text->measure_height(text, dialog_text_style(), content_width);

    return dialog_content_top + dialog_text_gap + text_height +
           dialog_footer_gap + engine::ui::theme::modal_footer_height + inset;
}

/** The dialog's three texts; bundled because swapping two of them at a call
    site still compiles and silently shows the wrong word. */
struct dialog_copy {
    std::string_view title;
    std::string_view text;
    std::string_view confirm;
};

card_dialog_action draw_dialog(frame_state &frame, float opacity,
                               bool interactive, const dialog_copy &copy,
                               bool cancel) {
    const float height = dialog_panel_height(frame, copy.text);

    const auto dp_width = static_cast<float>(frame.dp_width);
    const auto dp_height = static_cast<float>(frame.dp_height);

    const rect box{
        .x = (dp_width - dialog_panel_width) * 0.5f,
        .y = (dp_height - height) * 0.5f,
        .w = dialog_panel_width,
        .h = height,
    };

    const engine::ui::modal_scope guard{frame, opacity, !interactive};

    const rect content = dialog_panel(frame, box, copy.title, opacity);
    text_style style = dialog_text_style();

    style.tint = style.tint.scaled_alpha(opacity);

    const float text_height =
        frame.text->measure_height(copy.text, style, content.w);

    frame.text->draw(*frame.draw, copy.text,
                     {
                         .x = content.x,
                         .y = content.y + dialog_text_gap,
                         .w = content.w,
                         .h = text_height,
                     },
                     style);

    const rect footer{
        .x = content.x,
        .y = content.y + dialog_text_gap + text_height + dialog_footer_gap,
        .w = content.w,
        .h = engine::ui::theme::modal_footer_height,
    };

    if (!cancel) {
        engine::ui::button_style primary;
        primary.alpha = opacity;

        const bool pressed =
            engine::ui::button(frame, widget_key("panel-dialog-confirm"),
                               footer, copy.confirm, primary);

        if (interactive && enter_pressed(frame)) {
            return card_dialog_action::Confirm;
        }

        if (interactive && escape_pressed(frame)) {
            return card_dialog_action::Cancel;
        }

        return pressed ? card_dialog_action::Confirm : card_dialog_action::None;
    }

    const dialog_action action = dialog_footer(
        frame, footer,
        {
            .confirm = copy.confirm,
            .cancel = engine::i18n::tr(engine::i18n::key::commonCancel),
        },
        {.confirm_primary = true, .confirm_enabled = true, .opacity = opacity},
        widget_key("panel-dialog-confirm"), widget_key("panel-dialog-cancel"));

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
    return draw_dialog(
        frame, opacity, interactive,
        {
            .title = engine::i18n::tr(engine::i18n::key::dialogDeleteTitle),
            .text = text,
            .confirm = engine::i18n::tr(engine::i18n::key::commonDelete),
        },
        true);
}

card_dialog_action draw_package_modal(frame_state &frame, float opacity,
                                      bool interactive, std::string_view title,
                                      std::string_view text,
                                      std::string_view confirm, bool cancel) {
    return draw_dialog(frame, opacity, interactive,
                       {.title = title, .text = text, .confirm = confirm},
                       cancel);
}

card_dialog_action draw_message_modal(frame_state &frame, float opacity,
                                      bool interactive, std::string_view title,
                                      std::string_view text) {
    return draw_dialog(
        frame, opacity, interactive,
        {
            .title = title,
            .text = text,
            .confirm = engine::i18n::tr(engine::i18n::key::commonOk),
        },
        false);
}

std::string delete_confirm_text(core::state &game) {
    const char *name = nullptr;
    std::optional<std::string_view> key;

    switch (game.delete_type) {
    case core::delete_kind::Character:
        if (game.delete_index < game.data->characters().size()) {
            name = game.data->characters().at(game.delete_index).name.c_str();
            key = engine::i18n::key::dialogDeleteCharacter;
        }

        break;
    case core::delete_kind::Map:
        if (game.delete_index < game.data->maps().size()) {
            name = game.data->maps().at(game.delete_index).name.c_str();
            key = engine::i18n::key::dialogDeleteMap;
        }

        break;

    case core::delete_kind::Expression: {
        const data::character *entry = editor::current_character(game);

        if (entry != nullptr && game.delete_index < entry->expressions.size()) {
            name = entry->expressions.at(game.delete_index).name.c_str();
            key = engine::i18n::key::dialogDeleteExpression;
        }

        break;
    }

    case core::delete_kind::Scene: {
        const data::map *entry = editor::current_map(game);

        if (entry != nullptr && game.delete_index < entry->scenes.size()) {
            name = entry->scenes.at(game.delete_index).name.c_str();
            key = engine::i18n::key::dialogDeleteScene;
        }

        break;
    }
    case core::delete_kind::None:
        break;
    }

    if (name == nullptr || !key.has_value()) {
        return {};
    }

    return engine::i18n::format(*key, name);
}
} // namespace manotete::game::ui
