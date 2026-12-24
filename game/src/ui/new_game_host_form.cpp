#include "manotete/game/ui/new_game_host_form.h"

#include <algorithm>
#include <cstddef>
#include <limits>
#include <memory>
#include <string>
#include <string_view>

#include <SDL3/SDL.h>

#include "manotete/engine/core/utf8.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/surfaces.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/new_game_metrics.h"
#include "manotete/game/ui/new_game_online.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using engine::ui::button_style;
using engine::ui::color;
using engine::ui::frame;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::text_charset;
using engine::ui::text_style;
using engine::ui::widget_id;
using engine::ui::widget_key;
namespace i18n = engine::i18n;
namespace theme = engine::ui::theme;

constexpr float config_padding = 10.0F;
constexpr float checkbox_inset = 6.0F;
constexpr float control_gap = 8.0F;
constexpr int online_label_size = 14;
constexpr int minimum_fitted_size = 11;

/// How a label is fitted into its box: the available width, the preferred size
/// and the horizontal padding, bundled so the floats cannot trade places.
struct font_fit {
    float width = 0.0F;
    int preferred = 0;
    float padding = 0.0F;
};

/// Frame-drawing and state-mutating helpers for the new game host form module.
struct new_game_host_form_local {
    static int fitted_font_size(frame &frame, std::string_view text,
                                const font_fit &fit);
};

int new_game_host_form_local::fitted_font_size(frame &frame,
                                               std::string_view text,
                                               const font_fit &fit) {
    for (int size = fit.preferred; size > minimum_fitted_size; --size) {
        text_style style;
        style.size = size;

        if (frame.surfaces().text().measure(text, style) +
                (fit.padding * 2.0F) <=
            fit.width) {
            return size;
        }
    }

    return minimum_fitted_size;
}
} // namespace

struct new_game_host_form::impl {};

new_game_host_form::new_game_host_form() : impl_(std::make_unique<impl>()) {}

new_game_host_form::~new_game_host_form() = default;

void new_game_host_form::sync_form(core::game &game, new_game_state &state) {
    state.room_text = game.lobby().state().room_name.data();
    state.capacity_text = std::to_string(game.lobby().state().capacity);
    state.password_text = game.lobby().state().admin_password.data();
    state.port_text = std::to_string(game.lobby().state().port);
}

void new_game_host_form::store_form(core::game &game, new_game_state &state) {
    engine::core::utf8::utf8_prefix(state.room_text,
                                    std::numeric_limits<std::size_t>::max(),
                                    game.lobby().state().room_name.data(),
                                    game.lobby().state().room_name.size());

    game.lobby().state().capacity =
        std::clamp(SDL_atoi(state.capacity_text.data()), 1,
                   static_cast<int>(net::max_players));

    engine::core::utf8::utf8_prefix(state.password_text,
                                    std::numeric_limits<std::size_t>::max(),
                                    game.lobby().state().admin_password.data(),
                                    game.lobby().state().admin_password.size());

    game.lobby().state().port =
        std::clamp(SDL_atoi(state.port_text.data()), 1, 65535);
}

void new_game_host_form::draw_text_row(
    frame &frame, const rect &area, float top, std::string_view label_text,
    widget_id id, std::string &value, std::size_t max_length, bool masked,
    text_charset charset = text_charset::Any) {
    const row_boxes boxes = split_row(area, top);

    screen_helpers::field_label(frame,
                                {
                                    .x = boxes.label.x,
                                    .y = top,
                                    .w = boxes.label.w,
                                    .h = engine::ui::row_height,
                                },
                                label_text);

    if (masked) {
        form_helpers::password_field(frame, id, boxes.control, value,
                                     max_length);
    } else {
        frame.text_fields().text_input(id, boxes.control, value, max_length,
                                       false, 1.0F, charset);
    }
}

void new_game_host_form::draw_voice_row(
    frame &frame, core::game &game, new_game_state &state,
    online_config_dialog dialog, const voice_row_flags &flags, float main_x,
    const voice_row_texts &texts, const voice_row_widgets &widgets,
    const rect &area, float top) {
    const float label_width = area.w * wide_label_share;

    screen_helpers::field_label(
        frame,
        {.x = area.x, .y = top, .w = label_width, .h = engine::ui::row_height},
        texts.label);

    const rect main_box{
        .x = area.x + main_x,
        .y = top + checkbox_inset,
        .w = checkbox_size,
        .h = checkbox_size,
    };

    if (frame.buttons().checkbox(widgets.main_id, main_box, flags.checked,
                                 flags.primary_enabled) != flags.checked) {
        game.lobby_ui().toggle_voice_row(dialog);
    }

    const float online_left = main_x + checkbox_size + control_gap;

    const rect online_label{
        .x = area.x + online_left,
        .y = top,
        .w = std::max(0.0F, label_width - online_left - control_gap),
        .h = engine::ui::row_height,
    };

    if (online_label.w > 0.0F) {
        frame.surfaces().text().draw(
            frame.surfaces().draw(), texts.online, online_label,
            engine::ui::make_text_style(online_label_size, theme::secondary,
                                        text_align::Right,
                                        engine::ui::row_height));
    }

    const rect online_box{
        .x = area.x + label_width,
        .y = top + checkbox_inset,
        .w = checkbox_size,
        .h = checkbox_size,
    };

    if (frame.buttons().checkbox(widgets.online_id, online_box,
                                 flags.online_checked, flags.online_enabled) !=
        flags.online_checked) {
        game.lobby_ui().toggle_voice_online(dialog);
    }

    const float config_x = area.x + label_width + checkbox_size + control_gap;
    const float config_available = std::max(0.0F, area.right() - config_x);
    const float config_padding_total = (config_padding + theme::stroke) * 2.0F;

    const int config_size = new_game_host_form_local::fitted_font_size(
        frame, texts.config,
        {
            .width = config_available,
            .preferred = theme::small_size,
            .padding = config_padding + theme::stroke,
        });

    const text_style config_style =
        engine::ui::make_text_style(config_size, theme::body_text,
                                    text_align::Center, engine::ui::row_height);

    const float config_width =
        std::min(config_available,
                 frame.surfaces().text().measure(texts.config, config_style) +
                     config_padding_total);

    button_style style;
    style.disabled = !flags.config_enabled;
    style.font_size = config_size;

    if (frame.buttons().button(widgets.config_id,
                               {
                                   .x = config_x,
                                   .y = top,
                                   .w = std::max(1.0F, config_width),
                                   .h = engine::ui::row_height,
                               },
                               texts.config, style)) {
        game.lobby_ui().open_online_config(state, dialog);
    }
}

void new_game_host_form::draw_host_voice_rows(frame &frame, core::game &game,
                                              new_game_state &state,
                                              const voice_row_state &rows,
                                              const rect &inner, float top,
                                              float main_x) {
    draw_voice_row(frame, game, state, online_config_dialog::Tts,
                   {
                       .checked = rows.tts_checked,
                       .online_checked = rows.tts_online_checked,
                       .online_enabled = rows.tts_online_enabled,
                       .config_enabled = rows.tts_config_enabled,
                       .primary_enabled = true,
                   },
                   main_x,
                   {
                       .label = i18n::tr(i18n::key::roomTts),
                       .online = i18n::tr(i18n::key::roomUseOnlineApi),
                       .config = i18n::tr(i18n::key::roomConfigureOnlineApi),
                   },
                   {
                       .main_id = widget_key("new-voice"),
                       .online_id = widget_key("new-voice-online"),
                       .config_id = widget_key("new-voice-config"),
                   },
                   inner, top);

    top += engine::ui::row_height + row_gap;

    draw_voice_row(frame, game, state, online_config_dialog::Mt,
                   {
                       .checked = rows.mt_checked,
                       .online_checked = rows.mt_online_checked,
                       .online_enabled = rows.mt_online_enabled,
                       .config_enabled = rows.mt_config_enabled,
                       .primary_enabled = rows.mt_enabled,
                   },
                   main_x,
                   {
                       .label = i18n::tr(i18n::key::roomTtsAutoTranslate),
                       .online = i18n::tr(i18n::key::roomUseOnlineApi),
                       .config = i18n::tr(i18n::key::roomConfigureOnlineApi),
                   },
                   {
                       .main_id = widget_key("new-translation"),
                       .online_id = widget_key("new-translation-online"),
                       .config_id = widget_key("new-translation-config"),
                   },
                   inner, top);

    top += engine::ui::row_height + row_gap;

    draw_voice_row(frame, game, state, online_config_dialog::Bots,
                   {
                       .checked = rows.bots_checked,
                       .online_checked = rows.bots_online_checked,
                       .online_enabled = rows.bots_online_enabled,
                       .config_enabled = rows.bots_config_enabled,
                       .primary_enabled = true,
                   },
                   main_x,
                   {
                       .label = i18n::tr(i18n::key::roomBots),
                       .online = i18n::tr(i18n::key::roomUseOnlineApi),
                       .config = i18n::tr(i18n::key::roomConfigureOnlineApi),
                   },
                   {
                       .main_id = widget_key("new-bots"),
                       .online_id = widget_key("new-bots-online"),
                       .config_id = widget_key("new-bots-config"),
                   },
                   inner, top);
}

void new_game_host_form::draw_host_roles_row(frame &frame, core::game &game,
                                             new_game_state &state,
                                             const rect &inner, float top,
                                             float label_width) {
    const text_style button_text =
        engine::ui::make_text_style(theme::small_size, theme::body_text,
                                    text_align::Center, engine::ui::row_height);

    const float list_width =
        frame.surfaces().text().measure(i18n::tr(i18n::key::roomRoleList),
                                        button_text) +
        ((wide_button_padding + theme::stroke) * 2.0F);

    screen_helpers::field_label(
        frame,
        {.x = inner.x, .y = top, .w = label_width, .h = engine::ui::row_height},
        i18n::tr(i18n::key::roomHostRoles));

    const rect roles_box{
        .x = inner.x + label_width,
        .y = top + checkbox_inset,
        .w = checkbox_size,
        .h = checkbox_size,
    };

    game.lobby().state().host_roles =
        frame.buttons().checkbox(widget_key("new-host-roles"), roles_box,
                                 game.lobby().state().host_roles);

    button_style list_style;
    list_style.disabled = !game.lobby().state().host_roles;
    list_style.font_size = theme::small_size;

    if (frame.buttons().button(
            widget_key("new-role-list"),
            {
                .x = inner.x + label_width + checkbox_size + control_gap,
                .y = top,
                .w = list_width,
                .h = engine::ui::row_height,
            },
            i18n::tr(i18n::key::roomRoleList), list_style)) {
        game.lobby_ui().open_role_modal(state);
    }
}

void new_game_host_form::draw(frame &frame, core::game &game,
                              new_game_state &state, const rect &panel,
                              const voice_row_state &rows) {
    const rect interior = panel.inset(theme::stroke);

    const float form_height = section_height + row_gap +
                              (8.0F * (engine::ui::row_height + row_gap)) -
                              row_gap;

    const float scroll_height = form_height + (new_game_panel_padding * 2.0F);

    const rect base = interior.inset(new_game_panel_padding);

    // The form pays for the scroll bar's gutter only while it actually
    // scrolls, so a tall window keeps the full input width.
    const float usable_width = engine::ui::widget_detail::scroll_content_width(
        interior, scroll_height);

    const rect inner{
        .x = base.x,
        .y = base.y,
        .w = std::max(1.0F, usable_width - (new_game_panel_padding * 2.0F)),
        .h = base.h,
    };

    const float offset = frame.scrolling().scroll_area(widget_key("new-form"),
                                                       interior, scroll_height);

    float top = inner.y + section_height + row_gap - offset;

    form_helpers::section_title(frame, inner, inner.y - offset,
                                i18n::tr(i18n::key::hostSettings));

    draw_text_row(frame, inner, top, i18n::tr(i18n::key::roomName),
                  widget_key("new-room"), state.room_text,
                  net::name_capacity - 1, false);

    top += engine::ui::row_height + row_gap;

    draw_text_row(frame, inner, top, i18n::tr(i18n::key::roomPlayerLimit),
                  widget_key("new-capacity"), state.capacity_text, 3, false,
                  text_charset::Digits);

    top += engine::ui::row_height + row_gap;

    draw_text_row(frame, inner, top, i18n::tr(i18n::key::roomAdminPassword),
                  widget_key("new-password"), state.password_text,
                  net::password_capacity - 1, true);

    top += engine::ui::row_height + row_gap;

    draw_text_row(frame, inner, top, i18n::tr(i18n::key::roomUdpPort),
                  widget_key("new-port"), state.port_text, 5, false,
                  text_charset::Digits);

    top += engine::ui::row_height + row_gap;

    const text_style voice_label_style =
        engine::ui::make_text_style(theme::small_size, theme::secondary,
                                    text_align::Left, engine::ui::row_height);

    const float tts_label_width = frame.surfaces().text().measure(
        i18n::tr(i18n::key::roomTts), voice_label_style);

    const float mt_label_width = frame.surfaces().text().measure(
        i18n::tr(i18n::key::roomTtsAutoTranslate), voice_label_style);

    const float bots_label_width = frame.surfaces().text().measure(
        i18n::tr(i18n::key::roomBots), voice_label_style);

    const float voice_main_x =
        std::max({tts_label_width, mt_label_width, bots_label_width}) +
        control_gap;

    draw_host_voice_rows(frame, game, state, rows, inner, top, voice_main_x);

    draw_host_roles_row(frame, game, state, inner,
                        top + (3.0F * (engine::ui::row_height + row_gap)),
                        inner.w * wide_label_share);

    frame.scrolling().scroll_area_end(
        widget_key("new-form"), interior,
        {.content_height = scroll_height, .offset = offset}, 1.0F);
}
} // namespace manotete::game::ui
