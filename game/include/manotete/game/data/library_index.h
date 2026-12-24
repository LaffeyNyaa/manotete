#ifndef MANOTETE_GAME_DATA_LIBRARY_INDEX_H
#define MANOTETE_GAME_DATA_LIBRARY_INDEX_H

#include <memory>
#include <string>

#include "manotete/engine/core/sha256.h"

namespace manotete::game::data {
/// Indexes the content of this machine's own map and character libraries, so a
/// resource the room shares is served from a manual import instead of being
/// downloaded a second time. Two files are the same resource only when their
/// bytes match, so the index is keyed by digest, never by name.
class library_index {
  public:
    explicit library_index(const std::string &user_dir);
    ~library_index();

    library_index(const library_index &) = delete;
    library_index &operator=(const library_index &) = delete;
    library_index(library_index &&) = delete;
    library_index &operator=(library_index &&) = delete;

    /// Walks the two library folders on the calling thread and hashes the files
    /// on a worker; the walk only stats, so starting costs about a frame.
    /// Starting twice changes nothing.
    /// @throws std::bad_alloc when starting the hashing worker allocates.
    void start();

    /// Applies the hashes the worker finished; call once per frame.
    void pump();

    /// Whether every library file was hashed, so a miss is final. No download
    /// may start before this turns true, or a manual import and a download
    /// would race for one resource.
    [[nodiscard]] bool ready() const;

    /// The first library file with this content, or an empty path. The same
    /// bytes under two names collapse into the first one found, which keeps
    /// path-keyed work such as voice cloning from seeing one file twice.
    [[nodiscard]] std::string
    find(const engine::core::sha256_digest &digest) const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::data

#endif // MANOTETE_GAME_DATA_LIBRARY_INDEX_H
