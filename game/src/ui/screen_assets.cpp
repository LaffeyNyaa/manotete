#include "manotete/game/ui/screen_assets.h"

#include <cstddef>
#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "manotete/game/assets/cache.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/net/lobby.h"
#include "manotete/game/net/session.h"
#include "manotete/game/play/rules.h"
#include "manotete/game/ui/new_game_online.h"
#include "manotete/game/ui/online_api_dialog.h"
#include "manotete/game/ui/script_assets.h"
#include "manotete/game/ui/script_edit_voice_preview.h"
#include "manotete/game/ui/script_voice.h"

namespace manotete::game::ui {
namespace {
bool is_absolute_path(const std::string &path) {
    if (path.empty()) {
        return false;
    }

    if (path.front() == '/' || path.front() == '\\') {
        return true;
    }

    return path.size() >= 3 && path.at(1) == ':' &&
           (path.at(2) == '/' || path.at(2) == '\\');
}

/// Views find their key without building a string first.
struct path_hash {
    using is_transparent = void;

    std::size_t operator()(std::string_view path) const {
        return std::hash<std::string_view>{}(path);
    }
};

/// Prefetching a settled list repeats the same joins every frame, and only a
/// store rebuild moves the directory the join prepends.
struct screen_path_memo {
    static screen_path_memo &instance() {
        static screen_path_memo memo;
        return memo;
    }

    const std::string &resolve(core::state &game, std::string_view relative) {
        const std::string &directory = game.data->user_dir();

        if (directory != root) {
            entries.clear();
            root = directory;
        }

        const auto found = entries.find(relative);

        if (found != entries.end()) {
            return found->second;
        }

        if (entries.size() >= memo_limit) {
            entries.clear();
        }

        const std::string joined =
            core::absolute_path(game, std::string(relative));

        return entries.emplace(std::string(relative), joined).first->second;
    }

    static constexpr std::size_t memo_limit = 4096;

    std::string root;

    std::unordered_map<std::string, std::string, path_hash, std::equal_to<>>
        entries;
};

/// Stored assets are relative to the user dir, while session assets such as
/// role previews and the room thumbnail already arrive absolute.
std::string_view screen_path(core::state &game, const std::string &path) {
    if (is_absolute_path(path)) {
        return path;
    }

    return screen_path_memo::instance().resolve(game, path);
}

void append_texture(std::vector<std::string> &paths,
                    const std::string &relative) {
    if (!relative.empty()) {
        paths.push_back(relative);
    }
}

std::vector<std::string> screen_textures(core::state &game,
                                         core::screen target) {
    std::vector<std::string> paths;

    switch (target) {
    case core::screen::NewGame:
    case core::screen::MapList:
        for (const data::map &entry : game.data->maps()) {
            append_texture(paths, entry.thumbnail);
        }

        break;

    case core::screen::CharacterList:
        for (const data::character &entry : game.data->characters()) {
            if (!entry.expressions.empty()) {
                append_texture(paths, entry.expressions.front().sprite);
            }
        }

        break;

    case core::screen::CharacterEdit:
        if (const data::character *entry = editor::current_character(game)) {
            for (const data::expression &item : entry->expressions) {
                append_texture(paths, item.sprite);
            }
        }

        break;

    case core::screen::MapEdit:
        if (const data::map *map_data = editor::current_map(game)) {
            append_texture(paths, map_data->thumbnail);

            for (const data::scene &item : map_data->scenes) {
                append_texture(paths, item.image);
            }
        }

        break;

    case core::screen::SceneEdit:
        if (const data::scene *item = editor::current_scene(game)) {
            append_texture(paths, item->image);
        }

        break;

    case core::screen::JoinGame:
        if (game.session != nullptr) {
            append_texture(paths, game.session->thumbnail_path);
        }

        break;

    case core::screen::RoleSelect:
        for (const net::playable_role &role : net::playable_roles(game)) {
            append_texture(paths, role.preview);
        }

        break;

    case core::screen::ScriptEdit:
        paths = script_assets::script_paths(game);

        break;

    default:
        break;
    }

    return paths;
}

void reset_screen_view(core::state &game, core::screen from) {
    switch (from) {
    case core::screen::NewGame:
        if (game.new_view) {
            game.new_view->maps_ready = false;
            game.new_view->synced = false;
            game.lobby.role_list_open = false;
            close_online_voices(*game.new_view);
        }

        break;

    case core::screen::CharacterList:
    case core::screen::MapList:
        if (game.editor_view) {
            game.editor_view->assets_ready = false;
            game.editor_view->asset_paths.clear();
        }

        break;

    case core::screen::CharacterEdit:
        if (game.character_view) {
            game.character_view->expressions_ready = false;
        }

        break;

    case core::screen::MapEdit:
        game.map_editor.panning = false;
        game.map_editor.context_menu_open = false;

        if (game.map_view) {
            game.map_view->canvas_ready = false;
        }

        break;

    case core::screen::SceneEdit:
        if (game.scene_view) {
            game.scene_view->preview_ready = false;
            game.scene_view->preview_fade.reset();
        }

        break;

    case core::screen::ScriptEdit:
        script_voice::cancel(game);

        if (game.script_view) {
            script_edit::stop_voice_preview(game, *game.script_view);
            online_api_dialog::cancel(game.script_view->online_api);

            game.script_view->preview_active = false;
            game.script_view->black = preview_black{};
            game.script_view->background_src.clear();
            game.script_view->background_texture = engine::gpu::texture_none;
            game.script_view->stage_actors.clear();
            game.script_view->preview_sprite_sizes.clear();
        }

        break;

    case core::screen::Replay:
        play::reset(game);
        break;

    default:
        break;
    }
}
} // namespace

bool screen_assets_ready(core::state &game, core::screen target) {
    const std::vector<std::string> paths = screen_textures(game, target);
    return screen_paths_ready(game, paths);
}

bool screen_assets_ready(core::state &game, core::screen target,
                         std::vector<std::string> &paths,
                         std::size_t &revision) {
    if (revision != game.package_revision || paths.empty()) {
        paths = screen_textures(game, target);
        revision = game.package_revision;
    }

    return screen_paths_ready(game, paths);
}

bool screen_paths_ready(core::state &game,
                        const std::vector<std::string> &paths) {
    bool ready = true;

    for (const std::string &path : paths) {
        const std::string_view resolved = screen_path(game, path);

        game.assets->prefetch(resolved);

        if (!game.assets->settled(resolved)) {
            ready = false;
        }
    }

    return ready;
}

void release_screen_assets(core::state &game, core::screen from) {
    // The in-game server panel still shows the room thumbnail, so it stays
    // cached while the session runs; leaving the session drops it.
    if (from != core::screen::JoinGame || game.session == nullptr) {
        for (const std::string &relative : screen_textures(game, from)) {
            game.assets->drop(screen_path(game, relative));
        }
    }

    reset_screen_view(game, from);
}
} // namespace manotete::game::ui
