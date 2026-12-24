#include <string_view>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/net/session.h"
#include "manotete/game/play/rules.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/lobby_panel.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screens.h"

namespace manotete::game::ui {
namespace {
using engine::ui::frame;
using engine::ui::rect;
using engine::ui::text_align;

namespace theme = engine::ui::theme;

constexpr float loading_padding = 24.0F;
constexpr float loading_title_line = 29.0F;
constexpr float track_gap = 18.0F;
constexpr float track_height = 24.0F;
constexpr float detail_gap = 12.0F;
constexpr float line_height = 22.0F;
constexpr int loading_title_size = 24;

/// Frame-drawing and state-mutating helpers for the lobby loading module.
struct lobby_loading_local {
    static void draw_progress(frame &frame, const net::session &current);
    static void draw_closed(frame &frame, const net::session &current);
};

void lobby_loading_local::draw_progress(frame &frame,
                                        const net::session &current) {
    const float title_height =
        current.context().loading_title.empty() ? 0.0F : loading_title_line;

    const float detail_height =
        current.context().loading_detail.empty() ? 0.0F : line_height;

    const float sync_detail_height =
        current.context().loading_sync_detail.empty() ? 0.0F : line_height;

    const float error_height =
        current.context().loading_error.empty() ? 0.0F : line_height * 2.0F;

    const float height = title_height + track_gap + track_height + detail_gap +
                         detail_height + sync_detail_height + error_height;

    const rect panel = lobby_panel_box(
        frame, {.content_height = height, .padding = loading_padding});

    lobby_panel_helpers::draw_lobby_panel(frame, panel, 1.0F);

    const rect content = lobby_panel_content(panel, loading_padding);
    float top = content.y;

    if (title_height > 0.0F) {
        const engine::ui::text_style style = engine::ui::make_text_style(
            loading_title_size, theme::body_text, text_align::Center,
            title_height, engine::ui::font_face::Title);

        frame.surfaces().text().draw(
            frame.surfaces().draw(), current.context().loading_title,
            {.x = content.x, .y = top, .w = content.w, .h = title_height},
            style);

        top += title_height;
    }

    top += track_gap;

    frame.surfaces().progress_bar(
        {.x = content.x, .y = top, .w = content.w, .h = track_height},
        current.context().progress_shown);

    top += track_height + detail_gap;

    if (detail_height > 0.0F) {
        screen_helpers::label_elided(
            frame,
            {.x = content.x, .y = top, .w = content.w, .h = detail_height},
            current.context().loading_detail, theme::body_size,
            theme::secondary, text_align::Center);

        top += detail_height;
    }

    if (sync_detail_height > 0.0F) {
        screen_helpers::label_elided(
            frame,
            {.x = content.x, .y = top, .w = content.w, .h = sync_detail_height},
            current.context().loading_sync_detail, theme::body_size,
            theme::secondary, text_align::Center);

        top += sync_detail_height;
    }

    if (error_height > 0.0F) {
        engine::ui::text_style style = engine::ui::make_text_style(
            theme::body_size, theme::error, text_align::Center, line_height);

        style.wrap = true;

        frame.surfaces().text().draw(
            frame.surfaces().draw(), current.context().loading_error,
            {.x = content.x, .y = top, .w = content.w, .h = error_height},
            style);
    }
}

/// The reason a room closed, drawn behind the dialog the controller shows while
/// the loading screen fades out.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param current Currently selected value or position.
void lobby_loading_local::draw_closed(frame &frame,
                                      const net::session &current) {
    const std::string_view text =
        current.context().error.empty()
            ? engine::i18n::tr(engine::i18n::key::netDisconnected)
            : std::string_view(current.error_text());

    const rect center = lobby_center_area(frame);
    const float top = center.y + ((center.h - line_height) * 0.5F);

    screen_helpers::label_elided(
        frame, {.x = center.x, .y = top, .w = center.w, .h = line_height}, text,
        theme::body_size, theme::error, text_align::Center);
}
} // namespace

void ui::lobby_host::draw_loading() const {
    core::game &game = owner();
    frame &frame = game.ui()->frame();
    net::session *current = game.session();
    bool leaving = false;

    frame.surfaces().draw().fill(frame.metrics().viewport(), theme::backdrop);

    if (current == nullptr) {
        game.screens().set_screen(core::screen::Menu);
        return;
    }

    if (current->context().current_stage == net::stage::Playing) {
        game.reset_play();
        game.screens().set_screen(core::screen::PlayState);
        leaving = true;
    } else if (current->context().current_stage == net::stage::Preview &&
               !current->context().claim_requested &&
               !game.screens().transition_pending()) {
        game.screens().set_screen(core::screen::RoleSelect);
        leaving = true;
    }

    if (leaving) {
        frame.focus().set_interactive(false);
    }

    if (screen_helpers::page_header(
            frame, engine::i18n::tr(engine::i18n::key::loadingTitle)) &&
        !leaving) {
        game.screens().set_screen(core::screen::Menu);
    }

    if (!leaving && escape_pressed(frame)) {
        game.screens().set_screen(core::screen::Menu);
    }

    if (current->context().current_stage == net::stage::Closed) {
        lobby_loading_local::draw_closed(frame, *current);
        return;
    }

    lobby_loading_local::draw_progress(frame, *current);
}
} // namespace manotete::game::ui
