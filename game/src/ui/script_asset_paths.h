#ifndef MANOTETE_GAME_UI_SCRIPT_ASSET_PATHS_H
#define MANOTETE_GAME_UI_SCRIPT_ASSET_PATHS_H

#include <cstddef>
#include <string>
#include <vector>

namespace manotete::game::core {
class game;
}

namespace manotete::game::data {
struct map;
struct script_document;
struct script_scene_entry;
} // namespace manotete::game::data

namespace manotete::game::ui::detail {
/// Collects the asset paths the script editor's stage preview needs, so the
/// preview and its prefetch walk one list built by one recipe.
struct script_asset_paths {
    /// Adds one path when the relative name is set.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param paths Borrowed std::vector<std::string> supplied by the caller.
    /// @param relative Stored path of the voice inside the character folder.
    static void append(core::game &game, std::vector<std::string> &paths,
                       const std::string &relative);

    /// Adds a sprite per actor, falling back to the character's first
    /// expression exactly like the stage, so the preview never stalls on a
    /// missing one.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param scene Scene identifier selecting the displayed scene.
    /// @param paths Borrowed std::vector<std::string> supplied by the caller.
    /// @throws std::bad_alloc when allocating state or buffers.
    static void append_sprites(core::game &game,
                               const data::script_scene_entry &scene,
                               std::vector<std::string> &paths);

    /// Adds the map image and every actor sprite of one scene.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param script Script document being edited or exported.
    /// @param map Bound map whose scenes supply the background, or nullptr.
    /// @param index Zero-based index into the surrounding list.
    /// @param paths Borrowed std::vector<std::string> supplied by the caller.
    /// @throws std::bad_alloc when allocating state or buffers.
    static void append_scene(core::game &game,
                             const data::script_document &script,
                             const data::map *map, std::size_t index,
                             std::vector<std::string> &paths);

    /// One actor repeats across the lines of a scene, so drop the repeats
    /// before a per-frame `ready` walks the list.
    /// @param paths Borrowed std::vector<std::string> supplied by the caller.
    /// @throws std::bad_alloc when allocating state or buffers.
    static void dedupe(std::vector<std::string> &paths);
};
} // namespace manotete::game::ui::detail

#endif // MANOTETE_GAME_UI_SCRIPT_ASSET_PATHS_H
