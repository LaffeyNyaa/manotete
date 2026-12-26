#ifndef MANOTETE_GAME_NET_SNAPSHOT_ARCHIVE_LOADER_H
#define MANOTETE_GAME_NET_SNAPSHOT_ARCHIVE_LOADER_H

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

#include "manotete/engine/platform/archive.h"
#include "manotete/game/data/script.h"
#include "manotete/game/net/script_host.h"
#include "manotete/game/net/snapshot_archive_loader_types.h"

namespace manotete::game::data {
class store;
} // namespace manotete::game::data

namespace manotete::game::net::detail {
/// Turns one admin snapshot archive into the extracted library and the file
/// list the room must catalog for it, validating every entry and the manifest
/// before a single byte is written.
class snapshot_archive_loader {
  public:
    /// Whether the archive's manifest names a script id the room may use.
    /// @param bytes The raw manifest member of the archive.
    /// @param script_id Receives the id the manifest names.
    /// @return True when the manifest is well formed and its id is safe.
    /// @throws Nothing: a malformed manifest reports as a false result.
    [[nodiscard]] static bool
    manifest_id(const std::vector<std::uint8_t> &bytes, std::string &script_id);

    /// Validates one `data/` member and records it for extraction.
    /// @param entry The archive entry read from the manifest's archive.
    /// @param seen The rels already recorded, so a duplicate is refused.
    /// @param data_files The members to extract, extended on success.
    /// @param total_bytes The accounted payload, advanced on success.
    /// @return `None` when the member may be extracted.
    static script_error take_data(const engine::platform::archive::entry &entry,
                                  std::unordered_set<std::string> &seen,
                                  std::vector<snapshot_member> &data_files,
                                  std::uint64_t &total_bytes);

    /// Reads the archive and validates its manifest and `data/` members.
    /// @param job The snapshot job naming the archive to read.
    /// @param scan Receives the entries, the files to extract and the script
    /// id.
    /// @return `None` when the archive may be extracted.
    static script_error scan(const script_snapshot_job &job,
                             snapshot_archive_scan &scan);

    /// Loads the extracted library and resolves the document the manifest id
    /// names.
    /// @param root The directory the archive was extracted to.
    /// @param store Receives the loaded library.
    /// @param document Receives the resolved document, null on a miss.
    /// @param lines Receives the document's spoken line count.
    /// @param script_id The script id the manifest named.
    /// @return `None` when the library holds that document with at least one
    /// line.
    /// @throws std::bad_alloc when loading the library allocates.
    static script_error load_documents(const std::string &root,
                                       std::shared_ptr<data::store> &store,
                                       const data::script_document *&document,
                                       std::uint32_t &lines,
                                       const std::string &script_id);

    /// Hashes every file the loaded document needs, refusing an unsafe rel or
    /// an empty or oversized file.
    /// @param store The extracted library the document was read from.
    /// @param document The script document to publish.
    /// @param files Receives the hashed files.
    /// @return `None` when every file may be cataloged.
    /// @throws std::bad_alloc or std::exception when allocating or hashing.
    static script_error derive_files(const data::store &store,
                                     const data::script_document &document,
                                     std::vector<script_publish_file> &files);
};
} // namespace manotete::game::net::detail

#endif // MANOTETE_GAME_NET_SNAPSHOT_ARCHIVE_LOADER_H
