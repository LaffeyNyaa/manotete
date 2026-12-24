#ifndef MANOTETE_ENGINE_CORE_DIGEST_MEMO_H
#define MANOTETE_ENGINE_CORE_DIGEST_MEMO_H

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "manotete/engine/core/sha256.h"

namespace manotete::engine::core {
struct digest_memo_entry {
    std::uint64_t size = 0;
    std::int64_t modified = 0;
    sha256_digest digest{};
};

std::string digest_memo_file_name(const std::string &path);

std::vector<std::uint8_t> digest_memo_encode(const digest_memo_entry &entry);

/// @return Parsed entry, or nullopt when the bytes are not a well-formed entry.
std::optional<digest_memo_entry> digest_memo_decode(const std::uint8_t *data,
                                                    std::size_t size);

/// Keeps the digest of the large model files on disk so a file nobody has
/// touched is hashed once per machine instead of once per session.
class digest_memo {
  public:
    /// Uses the memo files in `directory`, creating it when needed.
    /// @throws std::bad_alloc when a container or string grows.
    explicit digest_memo(const std::string &directory);

    ~digest_memo();
    digest_memo(const digest_memo &) = delete;
    digest_memo &operator=(const digest_memo &) = delete;
    digest_memo(digest_memo &&) = delete;
    digest_memo &operator=(digest_memo &&) = delete;

    /// The digest of `path`; the memo is trusted only while the file keeps the
    /// size and modification time it was memoized with.
    /// @throws std::runtime_error when the file cannot be hashed.
    /// @throws std::bad_alloc when a container or string grows.
    sha256_digest digest(const std::string &path);

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::core

#endif // MANOTETE_ENGINE_CORE_DIGEST_MEMO_H
