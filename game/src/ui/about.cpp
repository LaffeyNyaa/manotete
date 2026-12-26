#include "manotete/game/ui/about.h"

#include <algorithm>
#include <cmath>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/about_page.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screen_host.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using engine::ui::frame;
using engine::ui::rect;

namespace i18n = engine::i18n;
namespace theme = engine::ui::theme;

/// The document pane takes the remaining width, so the list keeps a fixed share
/// and long lines can never squeeze it to an unreadable width.
constexpr float left_share = 0.3F;

constexpr float body_gap = 16.0F;
constexpr float column_gap = 16.0F;
constexpr float panel_padding = 16.0F;
} // namespace

void ui::screen_host::draw_about_license_list(core::game &game, frame &frame,
                                              const rect &left_inner) {
    detail::about_page::draw_license_list(frame, game.about(), left_inner,
                                          game.version());
}

void ui::screen_host::draw_about_document(core::game &game, frame &frame,
                                          const rect &right_inner) {
    detail::about_page::draw_document(frame, game.about(), right_inner);
}

void ui::screen_host::draw_about() const {
    core::game &game = owner();
    frame &frame = game.ui()->frame();

    frame.surfaces().draw().fill(frame.metrics().viewport(), theme::backdrop);

    if (screen_helpers::page_header(frame, i18n::tr(i18n::key::menuAbout))) {
        game.screens().set_screen(core::screen::Menu);
    }

    const rect body = page_body(frame, body_gap);
    const float top = body.y;
    const float height = std::max(0.0F, body.h);
    const float left_width = std::round(body.w * left_share);

    const rect left_panel{.x = body.x, .y = top, .w = left_width, .h = height};

    const rect right_panel{
        .x = left_panel.right() + column_gap,
        .y = top,
        .w = body.right() - left_panel.right() - column_gap,
        .h = height,
    };

    screen_helpers::page_panel(frame, left_panel);
    screen_helpers::page_panel(frame, right_panel);

    draw_about_license_list(game, frame, left_panel.inset(panel_padding));

    draw_about_document(game, frame, right_panel.inset(panel_padding));
}
} // namespace manotete::game::ui
