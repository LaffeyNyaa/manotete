#ifndef MANOTETE_GAME_DATA_STORE_H
#define MANOTETE_GAME_DATA_STORE_H

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace manotete::game::data {
struct character;
struct map;
struct map_scene_ref;
struct script_document;
struct startup_renames;

/// Owns the characters, maps and scripts stored under the user directory.
class store {
  public:
    /// Loads the whole library; throws std::runtime_error on failure.
    explicit store(const std::string &user_dir);

    ~store();

    store(const store &) = delete;
    store &operator=(const store &) = delete;
    store(store &&) = delete;
    store &operator=(store &&) = delete;

    [[nodiscard]] const std::string &user_dir() const;

    /// The loaded characters, modifiable in place.
    std::vector<character> &characters();

    [[nodiscard]] const std::vector<character> &characters() const;

    /// The loaded maps, modifiable in place.
    std::vector<map> &maps();

    [[nodiscard]] const std::vector<map> &maps() const;

    /// The loaded scripts, modifiable in place.
    std::vector<script_document> &scripts();

    [[nodiscard]] const std::vector<script_document> &scripts() const;

    character &character_create();

    /// Writes the character next to its assets; false when the file cannot be
    /// written.
    [[nodiscard]] bool character_save(const character &character) const;

    /// Deletes the character and its folder; false when the folder cannot be
    /// removed, which keeps the character in the list.
    bool character_delete(std::size_t index);

    map &map_create();

    /// Writes the map next to its assets; false when the file cannot be
    /// written.
    [[nodiscard]] bool map_save(const map &map) const;

    /// Deletes the map and its folder, unbinding every script that used it;
    /// false when the folder cannot be removed.
    bool map_delete(std::size_t index);

    /// Removes a map scene and follows through to the scripts bound to that
    /// map: an entry pointing at the removed scene loses its binding and later
    /// scenes shift down. false when the map or a script cannot be written.
    bool map_scene_remove(const map_scene_ref &ref);

    /// Snapshots a map scene's indoor echo into every script scene entry bound
    /// to it; false when a script cannot be written.
    bool map_scene_echo_changed(const map_scene_ref &ref, bool indoor_echo);

    /// Whether another character already carries this name; `except_id` names
    /// the character itself, which never counts against its own name.
    [[nodiscard]] bool
    character_name_taken(std::string_view name,
                         std::string_view except_id = {}) const;

    /// Whether another map already carries this name; `except_id` names the map
    /// itself, which never counts against its own name.
    [[nodiscard]] bool map_name_taken(std::string_view name,
                                      std::string_view except_id = {}) const;

    /// Reloads one character from disk, keeping its position when present.
    std::optional<std::size_t> character_reload(const std::string &id);

    /// Reloads one map from disk, keeping its position when present.
    std::optional<std::size_t> map_reload(const std::string &id);

    /// Creates a script whose id and folder use `name`, already validated and
    /// unique.
    script_document &script_create(const std::string &name);

    /// Writes the script next to its voices and merges the local state into
    /// its snapshot; false when a file cannot be written.
    [[nodiscard]] bool script_save(script_document &script);

    /// Writes the script without touching its snapshot, for restores and
    /// load-time repair; false when the file cannot be written.
    [[nodiscard]] bool script_save(const script_document &script) const;

    /// Deletes the script and its folder; false when the folder cannot be
    /// removed, which keeps the script in the list.
    bool script_delete(std::size_t index);

    /// Character folders that the load renamed to their display names.
    [[nodiscard]] const startup_renames &load_renames() const;

    /// Resolves a relative asset path under the user directory. Asset fields
    /// come from documents a package may have authored, so a path that leaves
    /// the library resolves to nothing rather than to a file outside it.
    /// @return Empty when \p relative is not a safe relative path.
    /// @throws std::bad_alloc when allocating the path.
    [[nodiscard]] std::string path(const std::string &relative) const;

    [[nodiscard]] std::string character_dir(const character &character) const;
    [[nodiscard]] std::string map_dir(const map &map) const;
    [[nodiscard]] std::string script_dir(const script_document &script) const;

    /// Brings a just-loaded library onto the id-is-display-name layout.
    /// @param data The library to migrate in place.
    /// @return The folder renames that were applied.
    static startup_renames migrate_store(store &data);

    /// Deletes an expression and its sprite file when no longer referenced.
    /// @param owner The library owning the character's folder.
    /// @param target The character whose expression is deleted.
    /// @param index The expression index to delete.
    /// @return Whether the expression was removed.
    static bool expression_delete(store &owner, character &target,
                                  std::size_t index);

    static std::string_view character_rename(store &data, std::size_t index,
                                             std::string_view name);

    static std::string_view map_rename(store &data, std::size_t index,
                                       std::string_view name);

    static std::string_view script_rename(store &data, std::size_t index,
                                          std::string_view name);

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::data

#endif // MANOTETE_GAME_DATA_STORE_H
