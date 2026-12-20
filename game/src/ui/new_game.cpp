#include <algorithm>
#include <cstddef>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/core/utf8.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/surfaces.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/state.h"
#include "manotete/game/net/lobby.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/new_game_metrics.h"
#include "manotete/game/ui/new_game_online.h"
#include "manotete/game/ui/new_game_roles.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screen_assets.h"
#include "manotete/game/ui/screens.h"
#include "manotete/game/ui/thumbnail_reveal.h"

namespace manotete::game::ui {
namespace {
using engine::ui::button_style;
using engine::ui::color;
using engine::ui::frame_state;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::text_charset;
using engine::ui::text_style;
using engine::ui::widget_id;
using engine::ui::widget_key;

namespace i18n = engine::i18n;
namespace theme = engine::ui::theme;

constexpr float content_gap = 16.0F;
constexpr float panel_gap = 20.0F;
constexpr float panel_padding = 16.0F;
constexpr float left_share = 0.42F;
constexpr float wide_label_share = 0.56F;
constexpr float start_width = 210.0F;
constexpr float map_card_size = 148.0F;
constexpr float map_card_gap = 12.0F;

constexpr card_grid_style map_grid_style{
    .width = map_card_size,
    .height = map_card_size,
    .gap = map_card_gap,
};

constexpr float map_grid_gap = 4.0F;
constexpr float map_empty_height = 22.0F;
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

int fitted_font_size(frame_state &frame, std::string_view text,
                     const font_fit &fit) {
    for (int size = fit.preferred; size > minimum_fitted_size; --size) {
        text_style style;
        style.size = size;

        if (frame.text->measure(text, style) + (fit.padding * 2.0F) <=
            fit.width) {
            return size;
        }
    }

    return minimum_fitted_size;
}

void draw_panel(frame_state &frame, const rect &box, const color &fill) {
    engine::ui::panel_surface(frame, box,
                              {.face = fill, .line = theme::border});
}

void sync_form(core::state &game, new_game_state &state) {
    state.room_text = game.lobby.room_name.data();
    state.capacity_text = std::to_string(game.lobby.capacity);
    state.password_text = game.lobby.admin_password.data();
    state.port_text = std::to_string(game.lobby.port);
}

void store_form(core::state &game, new_game_state &state) {
    engine::core::utf8_prefix(
        state.room_text, std::numeric_limits<std::size_t>::max(),
        game.lobby.room_name.data(), game.lobby.room_name.size());

    game.lobby.capacity = std::clamp(SDL_atoi(state.capacity_text.data()), 1,
                                     static_cast<int>(net::max_players));

    engine::core::utf8_prefix(
        state.password_text, std::numeric_limits<std::size_t>::max(),
        game.lobby.admin_password.data(), game.lobby.admin_password.size());

    game.lobby.port = std::clamp(SDL_atoi(state.port_text.data()), 1, 65535);
}

void draw_text_row(frame_state &frame, const rect &area, float top,
                   std::string_view label_text, widget_id id,
                   std::string &value, std::size_t max_length, bool masked,
                   text_charset charset = text_charset::Any) {
    const row_boxes boxes = split_row(area, top);

    field_label(frame,
                {
                    .x = boxes.label.x,
                    .y = top,
                    .w = boxes.label.w,
                    .h = engine::ui::row_height,
                },
                label_text);

    if (masked) {
        password_field(frame, id, boxes.control, value, max_length);
    } else {
        engine::ui::text_input(frame, id, boxes.control, value, max_length,
                               false, 1.0F, charset);
    }
}

/// The three texts of one voice row, kept together so a call site cannot mix a
/// row's label with its button captions.
struct voice_row_texts {
    std::string_view label;
    std::string_view online;
    std::string_view config;
};

/// The widget ids of one voice row, bundled for the same reason as its texts.
struct voice_row_widgets {
    widget_id main_id;
    widget_id online_id;
    widget_id config_id;
};

/// The checkbox states of one voice row; bundled because five adjacent bools
/// would pass silently in the wrong order.
struct voice_row_flags {
    bool checked = false;
    bool online_checked = false;
    bool online_enabled = false;
    bool config_enabled = false;
    bool primary_enabled = false;
};

void draw_voice_row(frame_state &frame, core::state &game,
                    new_game_state &state, online_config_dialog dialog,
                    const voice_row_flags &flags, float main_x,
                    const voice_row_texts &texts,
                    const voice_row_widgets &widgets, const rect &area,
                    float top) {
    const float label_width = area.w * wide_label_share;

    field_label(
        frame,
        {.x = area.x, .y = top, .w = label_width, .h = engine::ui::row_height},
        texts.label);

    const rect main_box{
        .x = area.x + main_x,
        .y = top + checkbox_inset,
        .w = checkbox_size,
        .h = checkbox_size,
    };

    if (engine::ui::checkbox(frame, widgets.main_id, main_box, flags.checked,
                             flags.primary_enabled) != flags.checked) {
        toggle_voice_row(game, dialog);
    }

    const float online_left = main_x + checkbox_size + control_gap;

    const rect online_label{
        .x = area.x + online_left,
        .y = top,
        .w = std::max(0.0F, label_width - online_left - control_gap),
        .h = engine::ui::row_height,
    };

    if (online_label.w > 0.0F) {
        frame.text->draw(*frame.draw, texts.online, online_label,
                         engine::ui::make_text_style(
                             online_label_size, theme::secondary,
                             text_align::Right, engine::ui::row_height));
    }

    const rect online_box{
        .x = area.x + label_width,
        .y = top + checkbox_inset,
        .w = checkbox_size,
        .h = checkbox_size,
    };

    if (engine::ui::checkbox(frame, widgets.online_id, online_box,
                             flags.online_checked,
                             flags.online_enabled) != flags.online_checked) {
        toggle_voice_online(game, dialog);
    }

    const float config_x = area.x + label_width + checkbox_size + control_gap;
    const float config_available = std::max(0.0F, area.right() - config_x);
    const float config_padding_total = (config_padding + theme::stroke) * 2.0F;

    const int config_size =
        fitted_font_size(frame, texts.config,
                         {
                             .width = config_available,
                             .preferred = theme::small_size,
                             .padding = config_padding + theme::stroke,
                         });

    const text_style config_style =
        engine::ui::make_text_style(config_size, theme::body_text,
                                    text_align::Center, engine::ui::row_height);

    const float config_width = std::min(
        config_available,
        frame.text->measure(texts.config, config_style) + config_padding_total);

    button_style style;
    style.disabled = !flags.config_enabled;
    style.font_size = config_size;

    if (engine::ui::button(frame, widgets.config_id,
                           {
                               .x = config_x,
                               .y = top,
                               .w = std::max(1.0F, config_width),
                               .h = engine::ui::row_height,
                           },
                           texts.config, style)) {
        open_online_config(game, state, dialog);
    }
}

/// The three online voice rows of the host form; returns the top of the row
/// after them.
float draw_host_voice_rows(frame_state &frame, core::state &game,
                           new_game_state &state, const voice_row_state &rows,
                           const rect &inner, float top, float main_x) {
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

    return top + engine::ui::row_height + row_gap;
}

/// The host-roles checkbox and the button that opens the role list editor.
void draw_host_roles_row(frame_state &frame, core::state &game,
                         new_game_state &state, const rect &inner, float top,
                         float label_width) {
    const text_style button_text =
        engine::ui::make_text_style(theme::small_size, theme::body_text,
                                    text_align::Center, engine::ui::row_height);

    const float list_width =
        frame.text->measure(i18n::tr(i18n::key::roomRoleList), button_text) +
        ((wide_button_padding + theme::stroke) * 2.0F);

    field_label(
        frame,
        {.x = inner.x, .y = top, .w = label_width, .h = engine::ui::row_height},
        i18n::tr(i18n::key::roomHostRoles));

    const rect roles_box{
        .x = inner.x + label_width,
        .y = top + checkbox_inset,
        .w = checkbox_size,
        .h = checkbox_size,
    };

    game.lobby.host_roles = engine::ui::checkbox(
        frame, widget_key("new-host-roles"), roles_box, game.lobby.host_roles);

    button_style list_style;
    list_style.disabled = !game.lobby.host_roles;
    list_style.font_size = theme::small_size;

    if (engine::ui::button(
            frame, widget_key("new-role-list"),
            {
                .x = inner.x + label_width + checkbox_size + control_gap,
                .y = top,
                .w = list_width,
                .h = engine::ui::row_height,
            },
            i18n::tr(i18n::key::roomRoleList), list_style)) {
        open_role_modal(game, state);
    }
}

void draw_host_form(frame_state &frame, core::state &game,
                    new_game_state &state, const rect &panel,
                    const voice_row_state &rows) {
    const rect interior = panel.inset(theme::stroke);

    const float form_height = section_height + row_gap +
                              (8.0F * (engine::ui::row_height + row_gap)) -
                              row_gap;

    const float scroll_height = form_height + (panel_padding * 2.0F);

    const rect base = interior.inset(panel_padding);

    // The form pays for the scroll bar's gutter only while it actually
    // scrolls, so a tall window keeps the full input width.
    const float usable_width = engine::ui::widget_detail::scroll_content_width(
        interior, scroll_height);

    const rect inner{
        .x = base.x,
        .y = base.y,
        .w = std::max(1.0F, usable_width - (panel_padding * 2.0F)),
        .h = base.h,
    };

    const float offset = engine::ui::scroll_area(frame, widget_key("new-form"),
                                                 interior, scroll_height);

    float top = inner.y + section_height + row_gap - offset;

    section_title(frame, inner, inner.y - offset,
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

    const float tts_label_width =
        frame.text->measure(i18n::tr(i18n::key::roomTts), voice_label_style);

    const float mt_label_width = frame.text->measure(
        i18n::tr(i18n::key::roomTtsAutoTranslate), voice_label_style);

    const float bots_label_width =
        frame.text->measure(i18n::tr(i18n::key::roomBots), voice_label_style);

    const float voice_main_x =
        std::max({tts_label_width, mt_label_width, bots_label_width}) +
        control_gap;

    top = draw_host_voice_rows(frame, game, state, rows, inner, top,
                               voice_main_x);

    draw_host_roles_row(frame, game, state, inner, top,
                        inner.w * wide_label_share);

    engine::ui::scroll_area_end(
        frame, widget_key("new-form"), interior,
        {.content_height = scroll_height, .offset = offset}, 1.0F);
}

/// How the map cards tile the grid band: the column count that fits a width
/// and the resulting grid height.
struct map_grid {
    std::size_t columns = 1;
    float height = 0.0F;
};

/// What a map grid is asked to fit: how many cards and in how wide a band.
struct map_grid_request {
    std::size_t count = 0;
    float width = 0.0F;
};

map_grid layout_maps(const map_grid_request &request) {
    std::size_t columns = 1;

    if (request.width > map_card_size) {
        columns = static_cast<std::size_t>((request.width + map_card_gap) /
                                           (map_card_size + map_card_gap));
    }

    const std::size_t rows = (request.count + columns - 1) / columns;

    const float height =
        rows == 0
            ? 0.0F
            : (static_cast<float>(rows) * (map_card_size + map_card_gap)) -
                  map_card_gap;

    return {.columns = columns, .height = height};
}

float maps_content_height(const map_grid &grid) {
    return section_height + map_grid_gap + grid.height + (panel_padding * 2.0F);
}

void draw_map_panel(frame_state &frame, core::state &game, const rect &panel,
                    bool assets_ready, float opacity) {
    const rect interior = panel.inset(theme::stroke);
    const rect base = interior.inset(panel_padding);
    const std::vector<data::map> &maps = game.data->maps();

    float grid_width = base.w;

    map_grid grid = layout_maps({.count = maps.size(), .width = grid_width});

    float content_height = maps_content_height(grid);

    // Only a scrolling grid repays the bar's gutter; a grid that fits keeps
    // the full width and its measured column count.
    if (engine::ui::widget_detail::scrolls(interior, content_height)) {
        grid_width =
            std::max(1.0F, base.w - engine::ui::widget_detail::scroll_gutter);

        grid = layout_maps({.count = maps.size(), .width = grid_width});
        content_height = maps_content_height(grid);
    }

    const float usable_width = engine::ui::widget_detail::scroll_content_width(
        interior, content_height);

    const rect inner{
        .x = base.x,
        .y = base.y,
        .w = std::max(1.0F, usable_width - (panel_padding * 2.0F)),
        .h = base.h,
    };

    const float offset = engine::ui::scroll_area(frame, widget_key("new-maps"),
                                                 interior, content_height);

    section_title(frame, inner, inner.y - offset, i18n::tr(i18n::key::pickMap));

    const float hint_top = inner.y + section_height + map_grid_gap - offset;

    if (maps.empty()) {
        field_label(
            frame,
            {.x = inner.x, .y = hint_top, .w = inner.w, .h = map_empty_height},
            i18n::tr(i18n::key::hintCreateMapFirst));
    } else if (!assets_ready) {
        field_label(
            frame,
            {.x = inner.x, .y = hint_top, .w = inner.w, .h = map_empty_height},
            i18n::tr(i18n::key::loadingTitle));
    } else {
        std::vector<card_view> cards;

        cards.reserve(maps.size());

        for (std::size_t index = 0; index < maps.size(); ++index) {
            const data::map &entry = maps.at(index);
            const image cover = load_image(game, entry.thumbnail);

            card_view card;

            card.name = entry.name;
            card.image = cover.texture;
            card.image_aspect = cover.aspect();
            card.fit = card_fit::Cover;

            card.selected =
                game.lobby.map_selected && game.lobby.map_index == index;

            cards.push_back(card);
        }

        const card_grid_result grid_result = draw_card_grid(
            frame, "map-card",
            {.x = inner.x, .y = hint_top, .w = grid_width, .h = grid.height},
            cards, "", map_grid_style, nullptr, opacity);

        if (grid_result.pressed.has_value()) {
            game.lobby.map_index = *grid_result.pressed;
            game.lobby.map_selected = true;
        }
    }

    engine::ui::scroll_area_end(
        frame, widget_key("new-maps"), interior,
        {.content_height = content_height, .offset = offset}, 1.0F);
}

void draw_start_hint(frame_state &frame, const core::lobby_state &lobby,
                     bool map_selected, bool map_has_scenes,
                     const rect &message_box) {
    std::string_view hint;

    if (lobby.message.at(0) == '\0') {
        if (!map_selected) {
            hint = i18n::tr(i18n::key::hintSelectMap);
        } else if (!map_has_scenes) {
            hint = i18n::tr(i18n::key::hintMapNoScenes);
        }
    }

    if (!hint.empty()) {
        label_elided(frame, message_box, hint, theme::body_size,
                     theme::secondary);
    }
}

/// Drops both role windows at once for a path that leaves the screen, so their
/// fades never outlive the page they belong to.
void drop_role_modals(core::state &game, new_game_state &state) {
    state.role_add_open = false;
    state.role_add_index = 0;
    state.role_add_dropdown_open = false;
    state.role_add_modal.reset();
    state.role_list_modal.reset();
    state.role_list_cancelled = false;
    game.lobby.role_list_open = false;
}

void draw_footer(frame_state &frame, core::state &game, const rect &footer,
                 bool map_selected, bool map_has_scenes, bool ready) {
    std::string_view message;

    if (game.lobby.message.at(0) != '\0') {
        message = game.lobby.message.data();
    }

    const rect hint_box{
        .x = footer.x,
        .y = footer.y,
        .w = std::max(1.0F, footer.w - start_width - content_gap),
        .h = footer.h,
    };

    if (!message.empty()) {
        label_elided(frame, hint_box, message, theme::body_size, theme::error);
    } else {
        draw_start_hint(frame, game.lobby, map_selected, map_has_scenes,
                        hint_box);
    }

    button_style style;
    style.primary = true;
    style.disabled = !ready;
    style.font_size = theme::body_size;

    const rect start{
        .x = footer.right() - start_width,
        .y = footer.y,
        .w = start_width,
        .h = theme::modal_footer_height,
    };

    if (engine::ui::button(frame, widget_key("new-start"), start,
                           i18n::tr(i18n::key::commonStart), style)) {
        new_game_state &state = *game.new_view;

        drop_role_modals(game, state);
        close_online_voices(state);
        net::start_host(game);
    }
}

void handle_escape(frame_state &frame, core::state &game,
                   new_game_state &state) {
    if (!consume_escape(frame)) {
        return;
    }

    if (frame.focus_id != 0) {
        frame.focus_id = 0;
        return;
    }

    if (state.role_add_open && state.role_add_dropdown_open) {
        state.role_add_dropdown_open = false;
        return;
    }

    if (online_api_dialog::dropdown_open(state.online,
                                         online_config_dialog::Tts) ||
        online_api_dialog::dropdown_open(state.online,
                                         online_config_dialog::Mt) ||
        online_api_dialog::dropdown_open(state.online,
                                         online_config_dialog::Bots)) {
        online_api_dialog::close_dropdowns(state.online,
                                           online_config_dialog::Tts);

        online_api_dialog::close_dropdowns(state.online,
                                           online_config_dialog::Mt);

        online_api_dialog::close_dropdowns(state.online,
                                           online_config_dialog::Bots);

        return;
    }

    if (state.floor_open) {
        state.floor_open = false;
        return;
    }

    if (state.role_add_open) {
        close_role_add_modal(state);
        return;
    }

    if (game.lobby.role_list_open) {
        cancel_role_modal(game);
        return;
    }

    if (online_api_dialog::is_open(state.online)) {
        online_api_dialog::close(state.online);
        return;
    }

    core::set_screen(game, core::screen::Menu);
}
} // namespace

void draw_new(core::state &game) {
    frame_state &frame = game.ui->frame();

    frame.draw->fill(frame.viewport, theme::backdrop);

    if (game.new_view == nullptr) {
        game.new_view = std::make_unique<new_game_state>();
    }

    new_game_state &state = *game.new_view;

    if (!state.synced) {
        sync_form(game, state);
        state.synced = true;
    }

    prune_missing_roles(game);
    store_form(game, state);
    handle_escape(frame, game, state);

    voice_row_state rows;
    const bool options_changed = sync_voice_options(game, rows);

    if (options_changed) {
        core::save_settings(game);
    }

    const bool modal_open =
        game.lobby.role_list_open || online_api_dialog::is_open(state.online);

    bool assets_ready = state.maps_ready;

    if (!assets_ready) {
        assets_ready = screen_assets_ready(game, core::screen::NewGame);
        state.maps_ready = assets_ready;
    }

    const float reveal =
        advance_thumbnail_reveal(frame, state.maps_fade, assets_ready, true);

    const std::vector<data::map> &maps = game.data->maps();

    const bool map_selected =
        game.lobby.map_selected && game.lobby.map_index < maps.size();

    const bool map_has_scenes =
        map_selected && !maps.at(game.lobby.map_index).scenes.empty();

    const bool ready = assets_ready && map_selected && map_has_scenes &&
                       game.lobby.room_name.at(0) != '\0';

    {
        std::optional<input_block> block;

        if (modal_open) {
            block.emplace(frame);
        }

        if (page_header(frame, i18n::tr(i18n::key::menuNewGame))) {
            drop_role_modals(game, state);
            close_online_voices(state);
            core::set_screen(game, core::screen::Menu);
        }

        const rect body = page_area(frame);
        const float panels_top = body.y + header_height + content_gap;
        const float footer_top = body.bottom() - theme::modal_footer_height;
        const float panels_height = footer_top - content_gap - panels_top;
        const float left_width = body.w * left_share;

        const rect left_panel{
            .x = body.x,
            .y = panels_top,
            .w = left_width,
            .h = panels_height,
        };

        const rect right_panel{
            .x = body.x + left_width + panel_gap,
            .y = panels_top,
            .w = body.w - left_width - panel_gap,
            .h = panels_height,
        };

        draw_panel(frame, left_panel, theme::surface);
        draw_panel(frame, right_panel, theme::panel);

        draw_host_form(frame, game, state, left_panel, rows);

        draw_map_panel(frame, game, right_panel, assets_ready, reveal);

        draw_footer(frame, game,
                    {
                        .x = body.x,
                        .y = footer_top,
                        .w = body.w,
                        .h = theme::modal_footer_height,
                    },
                    map_selected, map_has_scenes, ready);
    }

    if (game.lobby.role_list_open) {
        draw_role_modal(frame, game, state);
        draw_role_add_modal(frame, game, state);
    }

    draw_online_modals(game, state);
}
} // namespace manotete::game::ui
