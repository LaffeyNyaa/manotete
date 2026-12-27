#include <algorithm>
#include <array>
#include <string>
#include <string_view>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/menu_page.h"
#include "manotete/game/ui/screen_host.h"
#include "manotete/game/ui/version_badge.h"

namespace manotete::game::ui {
namespace {
using engine::ui::frame;
using engine::ui::rect;
using engine::ui::widget_key;
using menu_entry = menu_page::menu_entry;

constexpr float column_width = 220.0F;
constexpr float version_gap = 8.0F;

constexpr std::array<menu_entry, 5> left_rows = {
    {
        {
            .id = "menu-new",
            .key = engine::i18n::key::menuNewGame,
            .action = menu_page::enter_new_game,
        },
        {
            .id = "menu-join",
            .key = engine::i18n::key::menuJoinGame,
            .action = menu_page::enter_join_game,
        },
        {
            .id = "menu-settings",
            .key = engine::i18n::key::menuSettings,
            .action = menu_page::enter_settings,
        },
        {
            .id = "menu-about",
            .key = engine::i18n::key::menuAbout,
            .action = menu_page::enter_about,
        },
        {
            .id = "menu-exit",
            .key = engine::i18n::key::menuQuit,
            .action = menu_page::quit_game,
        },
    },
};

constexpr std::array<menu_entry, 4> right_rows = {
    {
        {
            .id = "menu-characters",
            .key = engine::i18n::key::menuCharacterEditor,
            .action = menu_page::enter_character_editor,
        },
        {
            .id = "menu-maps",
            .key = engine::i18n::key::menuMapEditor,
            .action = menu_page::enter_map_editor,
        },
        {
            .id = "menu-script",
            .key = engine::i18n::key::menuScriptEditor,
            .action = menu_page::enter_script_editor,
        },
        {
            .id = "menu-recordings",
            .key = engine::i18n::key::menuRecordingManager,
            .action = menu_page::enter_recordings,
        },
    },
};
} // namespace

void ui::screen_host::draw_menu() const {
    core::game &game = owner();
    frame &frame = game.ui()->frame();

    const auto width = static_cast<float>(frame.metrics().dp_width());

    const auto height = static_cast<float>(frame.metrics().dp_height());

    const float version_top = menu_page::version_top(height);

    const float column_bottom = version_top + menu_page::version_height;

    game.draw_menu_background();

    engine::ui::text_style style = engine::ui::make_text_style(
        16, engine::ui::rgb(0x6F6F7C), engine::ui::text_align::Right,
        menu_page::version_height);

    const std::string &version = version_badge::instance().text(game.version());

    const rect left_view{
        .x = menu_page::column_margin,
        .y = 0.0F,
        .w = column_width,
        .h = std::max(0.0F, column_bottom),
    };

    menu_page::draw_column(game, widget_key("menu-column-left"), left_view,
                           left_rows);

    const rect right_view{
        .x = width - menu_page::column_margin - column_width,
        .y = 0.0F,
        .w = column_width,
        .h = std::max(0.0F, version_top - version_gap),
    };

    menu_page::draw_column(game, widget_key("menu-column-right"), right_view,
                           right_rows);

    frame.surfaces().text().draw(
        frame.surfaces().draw(), version,
        {
            .x = width - menu_page::column_margin - column_width,
            .y = version_top,
            .w = column_width,
            .h = menu_page::version_height,
        },
        style);

    menu_page::draw_repository_link(game, version, style);
}
} // namespace manotete::game::ui
