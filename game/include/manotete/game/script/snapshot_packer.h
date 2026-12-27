#ifndef MANOTETE_GAME_SCRIPT_SNAPSHOT_PACKER_H
#define MANOTETE_GAME_SCRIPT_SNAPSHOT_PACKER_H

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <nlohmann/json.hpp>

#include "manotete/engine/platform/archive.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/script/room_snapshot.h"

namespace manotete::game::script {
/// Packs a room snapshot: it plans the files the host's publishing rules
/// require, writes the documents from the loaded models and assembles one ZIP
/// within the bounds the room server enforces.
struct snapshot_packer {
    /// What one snapshot build has accumulated so far: the packed entries, the
    /// names already taken and the total byte count, bundled so a writer never
    /// checks one without the others.
    struct snapshot_writer {
        std::vector<engine::platform::archive::entry> entries;
        std::unordered_set<std::string> names;
        std::size_t total = 0;
        room_snapshot_result result;
    };

    /// @param characters Read-only character list of the packer's library.
    /// @param id Borrowed character id; caller keeps ownership.
    /// @return The matching character, or nullptr when none or the id is empty.
    static const data::character *
    find_character(std::span<const data::character> characters,
                   std::string_view id);

    /// @param character Read-only character whose expressions are searched.
    /// @param wanted Borrowed expression or sprite name; caller keeps
    /// ownership.
    /// @return The matching expression, or nullptr when none or empty.
    static const data::expression *
    matched_expression(const data::character &character,
                       std::string_view wanted);

    /// Collects each character the script speaks through or carries as an
    /// actor, in first-reference order and without repeats.
    /// @param script Read-only script whose lines name the cast.
    /// @param characters Read-only character list of the packer's library.
    /// @return The referenced characters, borrowed from `characters`.
    /// @throws std::bad_alloc when the result list grows.
    static std::vector<const data::character *>
    referenced_characters(const data::script_document &script,
                          std::span<const data::character> characters);

    /// Selects the asset files the snapshot needs, mirroring the host's
    /// publishing set: every bound-map scene image and music track, each
    /// voice-ready line's voice and each matched actor sprite are required,
    /// while the map thumbnail and a referenced character's other assets are
    /// carried when the library has them.
    /// @param script Read-only script the snapshot plays.
    /// @param bound_map Map the script is bound to, or nullptr.
    /// @param characters Read-only character list of the packer's library.
    /// @return The planned files, unique and in planning order.
    /// @throws std::bad_alloc when the plan grows.
    static std::vector<room_snapshot_file>
    plan_files(const data::script_document &script, const data::map *bound_map,
               std::span<const data::character> characters);

    /// @param writer Read-only accumulator to inspect.
    /// @return True once the build recorded a failure status.
    [[nodiscard]] static bool failed(const snapshot_writer &writer);

    /// Adds the snapshot's own documents: the root manifest, the script, the
    /// bound map and every referenced character.
    /// @param writer Caller-owned accumulator the documents are packed into.
    /// @param script Read-only script the snapshot plays.
    /// @param bound_map Map the script is bound to, or nullptr.
    /// @param characters Read-only character list of the packer's library.
    /// @return True when every document was packed.
    /// @throws std::bad_alloc when a document or entry allocates.
    static bool
    add_snapshot_documents(snapshot_writer &writer,
                           const data::script_document &script,
                           const data::map *bound_map,
                           std::span<const data::character> characters);

    /// Reads one planned file from the packer's store and packs it, leaving an
    /// optional file out when the library lacks it.
    /// @param writer Caller-owned accumulator the file is packed into.
    /// @param source Read-only library copy the file is read from.
    /// @param item Planned file to read.
    /// @throws std::bad_alloc when the read buffer or an entry allocates.
    static void add_snapshot_file(snapshot_writer &writer,
                                  const room_snapshot_source &source,
                                  const room_snapshot_file &item);

    /// Writes the accumulated entries to one ZIP and checks the result against
    /// the room server's size bound.
    /// @param writer Read-only accumulator holding the packed entries.
    /// @param output_path Borrowed destination path; caller keeps ownership.
    /// @return The build outcome naming the output on any write failure.
    /// @throws std::bad_alloc when a status detail string allocates.
    static room_snapshot_result write_archive(const snapshot_writer &writer,
                                              const std::string &output_path);

  private:
    /// Records the plan for one relative path, marking an already planned file
    /// required when this call needs it.
    /// @param files Caller-owned plan the path is appended to.
    /// @param index Caller-owned lookup from relative path to plan position.
    /// @param rel Borrowed store-relative path; caller keeps ownership.
    /// @param required Whether the publishing rules need this file.
    /// @throws std::bad_alloc when the plan or its lookup grows.
    static void plan_file(std::vector<room_snapshot_file> &files,
                          std::unordered_map<std::string, std::size_t> &index,
                          std::string_view rel, bool required);

    /// Records the first failure only, so the earliest cause is the one a
    /// caller reports.
    /// @param writer Caller-owned accumulator the failure is recorded in.
    /// @param status Why the build failed.
    /// @param detail File or script the failure names.
    /// @throws std::bad_alloc when the detail string allocates.
    static void fail(snapshot_writer &writer, room_snapshot_status status,
                     std::string detail);

    /// Packs one entry unless its name is already taken, enforcing the entry
    /// count, the per-file size and the total byte bounds.
    /// @param writer Caller-owned accumulator the entry is packed into.
    /// @param name Archive entry name.
    /// @param bytes Entry payload.
    /// @param required Whether a missing or oversized payload fails the build.
    /// @param rel Borrowed store-relative path a failure names.
    /// @return True when the entry is packed or was already there.
    /// @throws std::bad_alloc when the name set or entry list grows.
    static bool add_entry(snapshot_writer &writer, std::string name,
                          std::vector<std::uint8_t> bytes, bool required,
                          std::string_view rel);

    /// Dumps one JSON document and packs it as a required entry.
    /// @param writer Caller-owned accumulator the entry is packed into.
    /// @param name Archive entry name.
    /// @param document Read-only document to dump.
    /// @param rel Borrowed store-relative path a failure names.
    /// @return True when the entry is packed or was already there.
    /// @throws std::bad_alloc when the dump, its bytes or the entry allocates.
    static bool add_json(snapshot_writer &writer, std::string name,
                         const nlohmann::ordered_json &document,
                         std::string_view rel);

    /// Plans the scene images, music tracks and thumbnail of the bound map.
    /// @param files Caller-owned plan the paths are appended to.
    /// @param index Caller-owned lookup from relative path to plan position.
    /// @param map Read-only map the script is bound to.
    /// @throws std::bad_alloc when the plan or its lookup grows.
    static void
    plan_bound_map_files(std::vector<room_snapshot_file> &files,
                         std::unordered_map<std::string, std::size_t> &index,
                         const data::map &map);

    /// Plans one line's voice and each matched actor sprite.
    /// @param files Caller-owned plan the paths are appended to.
    /// @param index Caller-owned lookup from relative path to plan position.
    /// @param line Read-only line to plan for.
    /// @param characters Read-only character list of the packer's library.
    /// @throws std::bad_alloc when the plan or its lookup grows.
    static void
    plan_line_files(std::vector<room_snapshot_file> &files,
                    std::unordered_map<std::string, std::size_t> &index,
                    const data::script_line &line,
                    std::span<const data::character> characters);

    /// Plans one character's voice sample, presets and expression sprites as
    /// optional files.
    /// @param files Caller-owned plan the paths are appended to.
    /// @param index Caller-owned lookup from relative path to plan position.
    /// @param character Read-only character to plan for.
    /// @throws std::bad_alloc when the plan or its lookup grows.
    static void
    plan_character_files(std::vector<room_snapshot_file> &files,
                         std::unordered_map<std::string, std::size_t> &index,
                         const data::character &character);
};
} // namespace manotete::game::script

#endif // MANOTETE_GAME_SCRIPT_SNAPSHOT_PACKER_H
