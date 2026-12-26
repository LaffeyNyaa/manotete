#ifndef MANOTETE_GAME_NET_SNAPSHOT_ARCHIVE_LOADER_TYPES_H
#define MANOTETE_GAME_NET_SNAPSHOT_ARCHIVE_LOADER_TYPES_H

#include <cstdint>
#include <string>
#include <vector>

#include "manotete/engine/platform/archive.h"

namespace manotete::game::net::detail {
/// One `data/` member of an admin snapshot archive, borrowing the bytes the
/// archive read left alive until extraction finishes.
struct snapshot_member {
    std::string rel;
    const std::vector<std::uint8_t> *bytes = nullptr;
};

/// Everything one scan of an admin snapshot archive collected: the raw entries,
/// the `data/` files to extract and the script id its manifest named.
struct snapshot_archive_scan {
    std::vector<engine::platform::archive::entry> entries;
    std::vector<snapshot_member> data_files;
    std::string script_id;
};
} // namespace manotete::game::net::detail

#endif // MANOTETE_GAME_NET_SNAPSHOT_ARCHIVE_LOADER_TYPES_H
