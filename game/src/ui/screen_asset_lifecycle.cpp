#include "manotete/game/ui/screen_asset_lifecycle.h"

#include <string>
#include <vector>

#include "manotete/game/assets/cache.h"
#include "manotete/game/core/game.h"
#include "manotete/game/net/lobby.h"
#include "manotete/game/net/session.h"
#include "manotete/game/play/rules.h"
#include "manotete/game/ui/new_game_online.h"
#include "manotete/game/ui/online_api_dialog.h"
#include "manotete/game/ui/script_edit_voice_preview.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/script_voice.h"
#include "manotete/game/ui/script_work_host.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui::detail {
void screen_asset_lifecycle::append_texture(std::vector<std::string> &paths,
                                            const std::string &relative) {
    if (!relative.empty()) {
        paths.push_back(relative);
    }
}

std::vector<std::string>
screen_asset_lifecycle::screen_textures(core::game &game, core::screen target) {
    std::vector<std::string> paths;

    switch (target) {
    case core::screen::NewGame:
    case core::screen::MapList:
        for (const data::map &entry : game.data()->maps()) {
            append_texture(paths, entry.thumbnail);
        }

        break;

    case core::screen::CharacterList:
        for (const data::character &entry : game.data()->characters()) {
            if (!entry.expressions.empty()) {
                append_texture(paths, entry.expressions.front().sprite);
            }
        }

        break;

    case core::screen::CharacterEdit:
        if (const data::character *entry = game.current_character()) {
            for (const data::expression &item : entry->expressions) {
                append_texture(paths, item.sprite);
            }
        }

        break;

    case core::screen::MapEdit:
        if (const data::map *map_data = game.current_map()) {
            append_texture(paths, map_data->thumbnail);

            for (const data::scene &item : map_data->scenes) {
                append_texture(paths, item.image);
            }
        }

        break;

    case core::screen::SceneEdit:
        if (const data::scene *item = game.current_scene()) {
            append_texture(paths, item->image);
        }

        break;

    case core::screen::JoinGame:
        if (game.session() != nullptr) {
            append_texture(paths, game.session()->context().thumbnail_path);
        }

        break;

    case core::screen::RoleSelect:
        for (const net::playable_role &role : game.playable_roles()) {
            append_texture(paths, role.preview);
        }

        break;

    case core::screen::ScriptEdit:
        paths = game.script_ui().script_paths();

        break;

    default:
        break;
    }

    return paths;
}

void screen_asset_lifecycle::reset_screen_view(core::game &game,
                                               core::screen from) {
    switch (from) {
    case core::screen::NewGame:
        if (game.new_view() != nullptr) {
            game.new_view()->maps_ready = false;
            game.new_view()->synced = false;
            game.lobby().state().role_list_open = false;
            new_game_online_helpers::close_online_voices(*game.new_view());
        }

        break;

    case core::screen::CharacterList:
    case core::screen::MapList:
        if (game.editor_view() != nullptr) {
            game.editor_view()->assets_ready = false;
            game.editor_view()->asset_paths.clear();
        }

        break;

    case core::screen::CharacterEdit:
        if (game.character_view() != nullptr) {
            game.character_view()->expressions_ready = false;
        }

        break;

    case core::screen::MapEdit:
        game.map_editor().panning = false;
        game.map_editor().context_menu_open = false;

        if (game.map_view() != nullptr) {
            game.map_view()->canvas_ready = false;
        }

        break;

    case core::screen::SceneEdit:
        if (game.scene_view() != nullptr) {
            game.scene_view()->preview_ready = false;
            game.scene_view()->preview_fade.reset();
        }

        break;

    case core::screen::ScriptEdit:
        game.script_work_ui().cancel();

        if (game.script_view() != nullptr) {
            game.script_ui().stop_voice_preview(*game.script_view());

            online_api_dialog::online_api_dialog_helpers::cancel(
                game.script_view()->online_api);

            game.script_view()->preview_active = false;
            game.script_view()->black = preview_black{};
            game.script_view()->background_src.clear();
            game.script_view()->background_texture = engine::gpu::texture_none;
            game.script_view()->stage_actors.clear();
            game.script_view()->preview_sprite_sizes.clear();
        }

        break;

    case core::screen::Replay:
        game.reset_play();
        break;

    default:
        break;
    }
}
} // namespace manotete::game::ui::detail
