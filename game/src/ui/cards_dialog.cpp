#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screen_host.h"

namespace manotete::game::ui {
namespace {
using engine::ui::frame;
using engine::ui::rect;
using engine::ui::text_style;
using engine::ui::widget_key;

constexpr float dialog_panel_width = 460.0F;
constexpr float dialog_text_gap = 8.0F;
constexpr float dialog_footer_gap = 16.0F;

text_style dialog_text_style() {
    text_style style = engine::ui::make_text_style(
        18, engine::ui::theme::body_text, engine::ui::text_align::Left, 24.0F);

    style.wrap = true;

    return style;
}

/// The separate text and control fades of the dialog body, bundled so the two
/// adjacent floats cannot trade places at a call site.
struct body_fade {
    float text_alpha;
    float control_opacity;
};

/// Frame-drawing and state-mutating helpers for the cards dialog module.
struct dialog_copy;

struct cards_dialog_local {
    static float dialog_panel_height(frame &frame, std::string_view text);

    static void draw_body(frame &frame, const rect &content,
                          std::string_view text, const body_fade &fade);

    static card_dialog_action draw_footer(frame &frame, const dialog_copy &copy,
                                          const rect &footer, bool interactive,
                                          bool cancel, float opacity);

    static card_dialog_action draw_dialog(frame &frame, float opacity,
                                          bool interactive,
                                          const dialog_copy &copy, bool cancel);
};

float cards_dialog_local::dialog_panel_height(frame &frame,
                                              std::string_view text) {
    const float inset = dialog_padding + engine::ui::theme::stroke;
    const float content_width = dialog_panel_width - (inset * 2.0F);

    const float text_height = frame.surfaces().text().measure_height(
        text, dialog_text_style(), content_width);

    return dialog_content_top + dialog_text_gap + text_height +
           dialog_footer_gap + engine::ui::theme::modal_footer_height + inset;
}

/// The dialog's three texts; bundled because swapping two of them at a call
/// site still compiles and silently shows the wrong word.
struct dialog_copy {
    std::string_view title;
    std::string_view text;
    std::string_view confirm;

    /// Whether the confirm button is a destructive action; only the delete
    /// confirmation sets it.
    bool danger = false;
};

void cards_dialog_local::draw_body(frame &frame, const rect &content,
                                   std::string_view text,
                                   const body_fade &fade) {
    text_style style = dialog_text_style();
    style.tint = style.tint.scaled_alpha(fade.text_alpha);

    const rect view{
        .x = content.x,
        .y = content.y,
        .w = content.w,
        .h = std::max(0.0F, content.h - dialog_footer_gap -
                                engine::ui::theme::modal_footer_height),
    };

    const float measured =
        frame.surfaces().text().measure_height(text, style, view.w);

    const float text_width = engine::ui::widget_detail::scroll_content_width(
        view, dialog_text_gap + measured);

    const float text_height =
        text_width < view.w
            ? frame.surfaces().text().measure_height(text, style, text_width)
            : measured;

    const float content_height = dialog_text_gap + text_height;

    const float offset = frame.scrolling().scroll_area(
        widget_key("panel-dialog-scroll"), view, content_height);

    frame.surfaces().text().draw(frame.surfaces().draw(), text,
                                 {
                                     .x = view.x,
                                     .y = view.y + dialog_text_gap - offset,
                                     .w = text_width,
                                     .h = text_height,
                                 },
                                 style);

    frame.scrolling().scroll_area_end(
        widget_key("panel-dialog-scroll"), view,
        {.content_height = content_height, .offset = offset},
        fade.control_opacity);
}

card_dialog_action cards_dialog_local::draw_footer(frame &frame,
                                                   const dialog_copy &copy,
                                                   const rect &footer,
                                                   bool interactive,
                                                   bool cancel, float opacity) {
    if (!cancel) {
        engine::ui::button_style primary;
        primary.alpha = opacity;

        const bool pressed = frame.buttons().button(
            widget_key("panel-dialog-confirm"), footer, copy.confirm, primary);

        if (interactive && enter_pressed(frame)) {
            return card_dialog_action::Confirm;
        }

        if (interactive && escape_pressed(frame)) {
            return card_dialog_action::Cancel;
        }

        return pressed ? card_dialog_action::Confirm : card_dialog_action::None;
    }

    const dialog_action action = form_helpers::dialog_footer(
        frame, footer,
        {
            .confirm = copy.confirm,
            .cancel = engine::i18n::tr(engine::i18n::key::commonCancel),
        },
        {
            .confirm_primary = true,
            .confirm_danger = copy.danger,
            .confirm_enabled = true,
            .opacity = opacity,
        },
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

card_dialog_action cards_dialog_local::draw_dialog(frame &frame, float opacity,
                                                   bool interactive,
                                                   const dialog_copy &copy,
                                                   bool cancel) {
    const float height =
        cards_dialog_local::dialog_panel_height(frame, copy.text);

    const dialog_window shell(frame,
                              {
                                  .width = dialog_panel_width,
                                  .height = height,
                                  .margin = page_padding_y,
                              },
                              copy.title, opacity, interactive);

    const float alpha = shell.alpha();
    const rect content = shell.content();

    draw_body(frame, content, copy.text,
              {.text_alpha = alpha, .control_opacity = opacity});

    const rect footer{
        .x = content.x,
        .y = content.bottom() - engine::ui::theme::modal_footer_height,
        .w = content.w,
        .h = engine::ui::theme::modal_footer_height,
    };

    return draw_footer(frame, copy, footer, interactive, cancel, opacity);
}
} // namespace

card_dialog_action cards_helpers::draw_delete_modal(frame &frame, float opacity,
                                                    bool interactive,
                                                    std::string_view text) {
    return cards_dialog_local::draw_dialog(
        frame, opacity, interactive,
        {
            .title = engine::i18n::tr(engine::i18n::key::dialogDeleteTitle),
            .text = text,
            .confirm = engine::i18n::tr(engine::i18n::key::commonDelete),
            .danger = true,
        },
        true);
}

card_dialog_action cards_helpers::draw_package_modal(
    frame &frame, float opacity, bool interactive, std::string_view title,
    std::string_view text, std::string_view confirm, bool cancel, bool danger) {
    return cards_dialog_local::draw_dialog(
        frame, opacity, interactive,
        {.title = title, .text = text, .confirm = confirm, .danger = danger},
        cancel);
}

card_dialog_action cards_helpers::draw_message_modal(frame &frame,
                                                     float opacity,
                                                     bool interactive,
                                                     std::string_view title,
                                                     std::string_view text) {
    return cards_dialog_local::draw_dialog(
        frame, opacity, interactive,
        {
            .title = title,
            .text = text,
            .confirm = engine::i18n::tr(engine::i18n::key::commonOk),
        },
        false);
}

std::string ui::screen_host::delete_confirm_text() const {
    core::game &game = owner();
    std::string_view name;
    std::string_view key;

    switch (game.delete_type()) {
    case core::delete_kind::Character:
        if (game.delete_index() < game.data()->characters().size()) {
            name = game.data()->characters().at(game.delete_index()).name;
            key = engine::i18n::key::dialogDeleteCharacter;
        }

        break;
    case core::delete_kind::Map:
        if (game.delete_index() < game.data()->maps().size()) {
            name = game.data()->maps().at(game.delete_index()).name;
            key = engine::i18n::key::dialogDeleteMap;
        }

        break;

    case core::delete_kind::Expression: {
        const data::character *entry = game.current_character();

        if (entry != nullptr &&
            game.delete_index() < entry->expressions.size()) {
            name = entry->expressions.at(game.delete_index()).name;
            key = engine::i18n::key::dialogDeleteExpression;
        }

        break;
    }

    case core::delete_kind::Scene: {
        const data::map *entry = game.current_map();

        if (entry != nullptr && game.delete_index() < entry->scenes.size()) {
            name = entry->scenes.at(game.delete_index()).name;
            key = engine::i18n::key::dialogDeleteScene;
        }

        break;
    }
    case core::delete_kind::None:
        break;
    }

    if (name.empty() || key.empty()) {
        return {};
    }

    return engine::i18n::format(key, name);
}
} // namespace manotete::game::ui
