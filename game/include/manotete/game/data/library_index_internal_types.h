#ifndef MANOTETE_GAME_DATA_LIBRARY_INDEX_INTERNAL_TYPES_H
#define MANOTETE_GAME_DATA_LIBRARY_INDEX_INTERNAL_TYPES_H

#include <mutex>
#include <string>
#include <vector>

#include "manotete/engine/core/sha256.h"

namespace manotete::game::data {
/// One directory walk in progress: the folder SDL is enumerating right now and
/// the files and folders the walk has still to visit.
struct walk_state {
    /// Game-form path of the directory SDL is enumerating right now, so the
    /// children are rebuilt with `file::join` instead of SDL's native
    /// separators.
    std::string enumerating;

    std::vector<std::string> files;
    std::vector<std::string> pending;
};

/// One hashed library file waiting to be folded into the index.
struct library_hit {
    engine::core::sha256_digest digest;
    std::string path;
};

/// The hand-over between the hashing worker and the frame that pumps it, so
/// the worker never touches the index the frame reads.
struct library_sink {
    std::mutex mutex;
    std::vector<library_hit> done;
    bool finished = false;
};
} // namespace manotete::game::data

#endif // MANOTETE_GAME_DATA_LIBRARY_INDEX_INTERNAL_TYPES_H
