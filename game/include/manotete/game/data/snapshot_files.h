#ifndef MANOTETE_GAME_DATA_SNAPSHOT_FILES_H
#define MANOTETE_GAME_DATA_SNAPSHOT_FILES_H

#include <string>
#include <string_view>
#include <vector>

#include "manotete/game/data/script_snapshot.h"

namespace manotete::game::data {
class store;
} // namespace manotete::game::data

namespace manotete::game::data::detail {
/// The characters a snapshot mirrors under `scripts/<script>/snapshot/`.
inline constexpr std::string_view snapshot_characters_folder = "characters";

/// The captured map's fixed folder; it is named for its role, not for the map
/// id, so a map rename moves no snapshot file.
inline constexpr std::string_view snapshot_map_folder = "map";

/// Keeps a script's snapshot sidecars in step with the library: the cast keeps
/// the expressions the library lost, the bound map keeps its frozen scenes, and
/// only a changed entry is written back with its files copied.
class snapshot_files {
  public:
    /// @param script Script document owning the snapshot.
    /// @return The snapshot folder relative to the user directory.
    /// @throws std::bad_alloc when a string grows.
    static std::string root(const script_document &script);

    /// @param script Script document owning the snapshot.
    /// @param id Character id the captured copy is filed under.
    /// @return The captured character's folder relative to the user directory.
    /// @throws std::bad_alloc when a string grows.
    static std::string character_prefix(const script_document &script,
                                        std::string_view id);

    /// @return The captured entry, or nullptr when the snapshot lacks it.
    static const character *find_character(const std::vector<character> &items,
                                           std::string_view id);

    /// @return The captured entry, or nullptr when the snapshot lacks it.
    static character *find_character(std::vector<character> &items,
                                     std::string_view id);

    /// Writes one document file, creating its parent folders first; false when
    /// the write fails, which leaves the previous copy standing.
    /// @param path Game-form path using forward slashes.
    /// @param text Borrowed UTF-8 text; must outlive the call.
    /// @return True when the document landed.
    /// @throws std::bad_alloc when a path or buffer grows.
    static bool write_document_file(const std::string &path,
                                    std::string_view text);

    /// Copies the library files one captured character stands for, keeping the
    /// snapshot's copies in step with the entries the merge just refreshed.
    /// @param data Store holding the in-memory library and its documents.
    /// @param local Library entity as currently stored, before capture.
    /// @param prefix Snapshot file prefix distinguishing captured copies.
    /// @throws std::bad_alloc when allocating state or buffers.
    static void copy_character_files(const store &data, const character &local,
                                     const std::string &prefix);

    /// @param data Store holding the in-memory library and its documents.
    /// @param local Library entity as currently stored, before capture.
    /// @param prefix Snapshot file prefix distinguishing captured copies.
    /// @throws std::bad_alloc when allocating state or buffers.
    static void copy_map_files(const store &data, const map &local,
                               const std::string &prefix);

    /// Merges every referenced character into the snapshot; a character the
    /// library lost keeps its captured copy untouched, so the script keeps its
    /// name, colour and sprites. True when any entry changed.
    /// @param merged Borrowed script_snapshot supplied by the caller.
    /// @param library Read-only std::vector<character> borrowed for the call.
    /// @param script Script document being edited or exported.
    /// @param prefix Snapshot file prefix distinguishing captured copies.
    /// @return True when the snapshot's cast changed.
    /// @throws std::bad_alloc when allocating state or buffers.
    static bool merge_snapshot_characters(script_snapshot &merged,
                                          const std::vector<character> &library,
                                          const script_document &script,
                                          const std::string &prefix);

    /// Merges the bound map: the scenes stay frozen so the stored map_scene
    /// indices keep naming the same pictures, and only the music list follows
    /// the library, adding new tracks without dropping ones the library
    /// deleted. True when the snapshot's map changed.
    /// @param merged Borrowed script_snapshot supplied by the caller.
    /// @param script Script document being edited or exported.
    /// @param local_map Borrowed map * pointer, or nullptr when absent.
    /// @param prefix Snapshot file prefix distinguishing captured copies.
    /// @return True when the snapshot's map changed.
    /// @throws std::bad_alloc when allocating state or buffers.
    static bool merge_snapshot_map(script_snapshot &merged,
                                   const script_document &script,
                                   const map *local_map,
                                   const std::string &prefix);

  private:
    struct impl;
};
} // namespace manotete::game::data::detail

#endif // MANOTETE_GAME_DATA_SNAPSHOT_FILES_H
