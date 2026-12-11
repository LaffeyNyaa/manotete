#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <utility>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/media/image.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/state.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/net/lobby.h"
#include "manotete/game/ui/github_icon_embedded.h"
#include "manotete/game/ui/recording_manager.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screens.h"
#include "manotete/game/ui/script_flow.h"

namespace manotete::game::ui {
namespace {
constexpr float column_width = 220.0f;
constexpr float column_margin = 20.0f;
constexpr float button_height = 46.0f;
constexpr float button_step = 56.0f;
constexpr float column_bottom = 720.0f - column_margin;
constexpr float right_column_top = 459.0f;
constexpr float version_top = 681.0f;
constexpr float version_height = 19.0f;
constexpr float first_row_margin = 10.0f;
constexpr int menu_font = 20;

void enter_settings(core::state &game) {
    core::save_settings(game);
    core::set_screen(game, core::screen::Settings);
}

void enter_about(core::state &game) {
    core::set_screen(game, core::screen::About);
}

void enter_new_game(core::state &game) { net::lobby_enter_new(game); }

void enter_join_game(core::state &game) { net::lobby_enter_join(game); }

void quit_game(core::state &game) { game.app->stop(); }

void enter_character_editor(core::state &game) {
    editor::enter_character_list(game);
}

void enter_map_editor(core::state &game) { editor::enter_map_list(game); }

void enter_script_editor(core::state &game) { script_flow::enter_list(game); }

void enter_recordings(core::state &game) {
    enter_recording_manager(game);
    core::set_screen(game, core::screen::RecordingManager);
}

struct menu_entry {
    const char *id;
    std::string_view key;
    void (*action)(core::state &);
};

const menu_entry left_rows[] = {
    {"menu-new", engine::i18n::key::menuNewGame, enter_new_game},

    {"menu-join", engine::i18n::key::menuJoinGame, enter_join_game},

    {"menu-settings", engine::i18n::key::menuSettings, enter_settings},

    {"menu-about", engine::i18n::key::menuAbout, enter_about},

    {"menu-exit", engine::i18n::key::menuQuit, quit_game},
};

const menu_entry right_rows[] = {
    {"menu-characters", engine::i18n::key::menuCharacterEditor,
     enter_character_editor},

    {"menu-maps", engine::i18n::key::menuMapEditor, enter_map_editor},

    {"menu-script", engine::i18n::key::menuScriptEditor, enter_script_editor},

    {"menu-recordings", engine::i18n::key::menuRecordingManager,
     enter_recordings},
};

float column_top(std::size_t count) {
    return column_bottom - static_cast<float>(count) * button_step +
           first_row_margin;
}

void draw_column(core::state &game, float x, float top, const menu_entry *rows,
                 std::size_t count) {
    frame_state &frame = game.ui->frame();

    for (std::size_t index = 0; index < count; ++index) {
        const rect box{x, top + static_cast<float>(index) * button_step,
                       column_width, button_height};

        engine::ui::button_style style;
        style.font_size = menu_font;

        if (engine::ui::button(frame, widget_key(rows[index].id), box,
                               engine::i18n::tr(rows[index].key), style)) {
            rows[index].action(game);
        }
    }
}

constexpr float icon_size = 20.0f;
constexpr float icon_gap = 8.0f;

constexpr char repository_url[] = "https://github.com/LaffeyNyaa/manotete";

engine::gpu::texture_id repository_icon(core::state &game) {
    if (game.github_icon != engine::gpu::texture_none || game.gpu == nullptr) {
        return game.github_icon;
    }

    auto decoded = engine::media::image::decode(github_webp, github_webp_size);

    if (!decoded.has_value()) {
        return engine::gpu::texture_none;
    }

    engine::media::image icon = std::move(*decoded);
    icon.premultiply_alpha();

    game.github_icon = game.gpu->texture_create_rgba8(
        icon.pixels.data(), static_cast<std::uint32_t>(icon.width),
        static_cast<std::uint32_t>(icon.height));

    return game.github_icon;
}

void draw_repository_link(core::state &game, std::string_view version,
                          float width, const engine::ui::text_style &style) {
    frame_state &frame = game.ui->frame();
    const float right = width - column_margin;

    const rect box{right - frame.text->measure(version, style) - icon_gap -
                       icon_size,
                   version_top + (version_height - icon_size) * 0.5f, icon_size,
                   icon_size};

    const engine::ui::widget_id id = widget_key("menu-github");

    engine::ui::widget_state &state = frame.state(id);
    const bool pressed = engine::ui::pressable(frame, id, box, state, true);

    engine::ui::image_style icon_style;

    icon_style.tint = engine::ui::mix(engine::ui::rgb(0x6F6F7C),
                                      engine::ui::theme::body_text, state.hover)
                          .scaled_alpha(1.0f - state.press * 0.35f);

    icon_style.cover = false;

    const engine::gpu::texture_id texture = repository_icon(game);

    if (texture != engine::gpu::texture_none) {
        frame.draw->image(texture, box, icon_style, 1.0f);
    }

    if (pressed && !SDL_OpenURL(repository_url)) {
        engine::core::log_warning(engine::i18n::key::logOpenUrlFailed,
                                  SDL_GetError());
    }
}
} // namespace

void draw_menu(core::state &game) {
    frame_state &frame = game.ui->frame();

    const float width = static_cast<float>(frame.dp_width);

    core::draw_menu_background(game);

    engine::ui::text_style style = engine::ui::make_text_style(
        16, engine::ui::rgb(0x6F6F7C), engine::ui::text_align::Right,
        version_height);

    // The version is fixed for the whole run, so the badge is formatted once.
    static const std::string version = std::format("V{}", game.version);

    draw_column(game, column_margin, column_top(std::size(left_rows)),
                left_rows, std::size(left_rows));

    draw_column(game, width - column_margin - column_width, right_column_top,
                right_rows, std::size(right_rows));

    frame.text->draw(*frame.draw, version,

                     {width - column_margin - column_width, version_top,
                      column_width, version_height},

                     style);

    draw_repository_link(game, version, width, style);
}
} // namespace manotete::game::ui
