#ifndef MANOTETE_ENGINE_PLATFORM_ZIP_WRITER_H
#define MANOTETE_ENGINE_PLATFORM_ZIP_WRITER_H

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace manotete::engine::platform::archive {
struct entry;
}

namespace manotete::engine::platform::archive::detail {
/// Sequential writer over one ZIP file on disk, tracking the byte offset each
/// local header and data block starts at.
class zip_writer {
  public:
    explicit zip_writer(const std::string &path);
    ~zip_writer();

    zip_writer(const zip_writer &) = delete;
    zip_writer &operator=(const zip_writer &) = delete;
    zip_writer(zip_writer &&) = delete;
    zip_writer &operator=(zip_writer &&) = delete;

    [[nodiscard]] bool valid() const;
    bool write(const void *data, std::size_t size);
    [[nodiscard]] std::uint64_t position() const;
    bool finish();

    /// Writes all `entries` into one ZIP file at `path`.
    /// @throws std::bad_alloc when buffers grow.
    static bool write_zip(const std::string &path,
                          const std::vector<archive::entry> &entries);

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::platform::archive::detail

#endif // MANOTETE_ENGINE_PLATFORM_ZIP_WRITER_H
