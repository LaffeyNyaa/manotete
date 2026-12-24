#ifndef MANOTETE_ENGINE_PLATFORM_FILE_H
#define MANOTETE_ENGINE_PLATFORM_FILE_H

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

#include "manotete/engine/platform/file_io.h"

namespace manotete::engine::platform::file {
/// A read handle kept open across calls: `read_range` reopens the file every
/// time, which costs more than the read once a sender streams a file chunk by
/// chunk, so streaming belongs here and one-off reads stay on `read_range`.
class stream {
  public:
    /// Opens `path` for reading, or returns null when it cannot be opened.
    /// @throws std::bad_alloc or std::runtime_error when the handle cannot be
    /// created.
    static std::unique_ptr<stream> open(const std::string &path);

    ~stream();

    stream(const stream &) = delete;
    stream &operator=(const stream &) = delete;
    stream(stream &&) = delete;
    stream &operator=(stream &&) = delete;

    /// @return False on a short or failed read; the handle stays usable at
    /// another offset.
    bool read_at(std::uint64_t offset, void *data, std::size_t byte_count);

  private:
    stream();

    struct impl;
    std::unique_ptr<impl> impl_;
};

/// @param extension Extension with or without the leading dot, matched
/// case-insensitively.
bool has_extension(const std::string &path, std::string_view extension);

/// File name without its directory or extension, for display and stored ids.
/// @throws std::bad_alloc when a container or string grows.
std::string stem(const std::string &path);

std::string join(const path_child &child);
} // namespace manotete::engine::platform::file

#endif // MANOTETE_ENGINE_PLATFORM_FILE_H
