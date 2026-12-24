#include "manotete/game/ui/new_game_view.h"

#include <memory>
#include <optional>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/surfaces.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/input_block.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/new_game_footer.h"
#include "manotete/game/ui/new_game_host_form.h"
#include "manotete/game/ui/new_game_map_panel.h"
#include "manotete/game/ui/new_game_metrics.h"
#include "manotete/game/ui/new_game_online.h"
#include "manotete/game/ui/new_game_roles.h"
#include "manotete/game/ui/online_api_dialog.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screen_host.h"
#include "manotete/game/ui/screens.h"
#include "manotete/game/ui/thumbnail_reveal.h"

namespace manotete::game::ui {
namespace {
using engine::ui::frame;
using engine::ui::rect;
namespace i18n = engine::i18n;
namespace theme = engine::ui::theme;
} // namespace

struct new_game_view::impl {
    new_game_host_form host_form;
    new_game_map_panel map_panel;
    new_game_footer footer;
};

new_game_view::new_game_view() : impl_(std::make_unique<impl>()) {}

new_game_view::~new_game_view() = default;

void new_game_view::handle_escape(engine::ui::frame &frame, core::game &game,
                                  new_game_state &state) {
    if (!screen_helpers::consume_escape(frame)) {
        return;
    }

    if (frame.focus().text_focus_id() != 0) {
        frame.focus().clear_text_focus();
        return;
    }

    if (frame.focus().focus_id() != 0) {
        frame.focus().set_focus_id(0);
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
        online_api_dialog::online_api_dialog_helpers::close_dropdowns(
            state.online, online_config_dialog::Tts);

        online_api_dialog::online_api_dialog_helpers::close_dropdowns(
            state.online, online_config_dialog::Mt);

        online_api_dialog::online_api_dialog_helpers::close_dropdowns(
            state.online, online_config_dialog::Bots);

        return;
    }

    if (state.floor_open) {
        state.floor_open = false;
        return;
    }

    if (state.role_add_open) {
        new_game_roles_helpers::close_role_add_modal(state);
        return;
    }

    if (game.lobby().state().role_list_open) {
        game.lobby_ui().cancel_role_modal();
        return;
    }

    if (online_api_dialog::is_open(state.online)) {
        online_api_dialog::online_api_dialog_helpers::close(state.online);
        return;
    }

    game.screens().set_screen(core::screen::Menu);
}

void new_game_view::draw_page(engine::ui::frame &frame, core::game &game,
                              new_game_state &state,
                              const voice_row_state &rows,
                              const new_game_page_flags &flags) {
    std::optional<input_block> block;

    if (flags.modal_open) {
        block.emplace(frame);
    }

    if (screen_helpers::page_header(frame, i18n::tr(i18n::key::menuNewGame))) {
        new_game_footer::drop_role_modals(game, state);
        new_game_online_helpers::close_online_voices(state);
        game.screens().set_screen(core::screen::Menu);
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

    frame.surfaces().panel_surface(
        left_panel, {.face = theme::surface, .line = theme::border});

    frame.surfaces().panel_surface(
        right_panel, {.face = theme::panel, .line = theme::border});

    new_game_host_form::draw(frame, game, state, left_panel, rows);

    new_game_map_panel::draw(frame, game, right_panel, flags.assets_ready,
                             flags.reveal);

    new_game_footer::draw(frame, game,
                          {
                              .x = body.x,
                              .y = footer_top,
                              .w = body.w,
                              .h = theme::modal_footer_height,
                          },
                          flags.map_selected, flags.map_has_scenes,
                          flags.ready);
}

void new_game_view::draw(core::game &game) {
    frame &frame = game.ui()->frame();

    frame.surfaces().draw().fill(frame.metrics().viewport(), theme::backdrop);

    if (game.new_view() == nullptr) {
        game.new_view_slot() = std::make_unique<new_game_state>();
    }

    new_game_state &state = *game.new_view();

    if (!state.synced) {
        new_game_host_form::sync_form(game, state);
        state.synced = true;
    }

    game.lobby_ui().prune_missing_roles();
    new_game_host_form::store_form(game, state);
    handle_escape(frame, game, state);

    voice_row_state rows;
    const bool options_changed = game.lobby_ui().sync_voice_options(rows);

    if (options_changed) {
        game.save_settings();
    }

    bool assets_ready = state.maps_ready;

    if (!assets_ready) {
        assets_ready =
            game.screens_ui().screen_assets_ready(core::screen::NewGame);

        state.maps_ready = assets_ready;
    }

    const float reveal = thumbnail_reveal_helpers::advance_thumbnail_reveal(
        frame, state.maps_fade, assets_ready, true);

    const std::vector<data::map> &maps = game.data()->maps();

    const bool map_selected = game.lobby().state().map_selected &&
                              game.lobby().state().map_index < maps.size();

    const bool map_has_scenes =
        map_selected && !maps.at(game.lobby().state().map_index).scenes.empty();

    const bool ready = assets_ready && map_selected && map_has_scenes &&
                       game.lobby().state().room_name.at(0) != '\0';

    const new_game_page_flags flags{
        .modal_open = game.lobby().state().role_list_open ||
                      online_api_dialog::is_open(state.online),
        .assets_ready = assets_ready,
        .map_selected = map_selected,
        .map_has_scenes = map_has_scenes,
        .ready = ready,
        .reveal = reveal,
    };

    draw_page(frame, game, state, rows, flags);

    if (game.lobby().state().role_list_open) {
        game.lobby_ui().draw_role_modal(frame, state);
        new_game_roles_helpers::draw_role_add_modal(frame, game, state);
    }

    game.lobby_ui().draw_online_modals(state);
}
} // namespace manotete::game::ui
