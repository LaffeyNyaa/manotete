#ifndef MANOTETE_ENGINE_PLATFORM_ZIP_CONTAINER_WRITER_H
#define MANOTETE_ENGINE_PLATFORM_ZIP_CONTAINER_WRITER_H

#include <memory>
#include <string>

namespace manotete::engine::platform::archive {
struct entry;
}

namespace manotete::engine::platform::archive::detail {
/// Writes one archive through miniz's writer against the staged file, keeping
/// the plain ZIP format: miniz switches to ZIP64 on its own once a size or the
/// entry count crosses a 32-bit field, so every such crossing is recorded here
/// and the write is refused instead.
class zip_container_writer {
  public:
    /// @throws std::bad_alloc when the staging handle or the failure string
    /// cannot be created.
    explicit zip_container_writer(const std::string &path);

    ~zip_container_writer();

    zip_container_writer(const zip_container_writer &) = delete;
    zip_container_writer &operator=(const zip_container_writer &) = delete;
    zip_container_writer(zip_container_writer &&) = delete;
    zip_container_writer &operator=(zip_container_writer &&) = delete;

    [[nodiscard]] bool valid() const;

    /// Why the write stopped, or empty while it is still healthy.
    [[nodiscard]] const std::string &failure() const;

    /// Deflates one entry and appends it to the archive.
    /// @throws std::bad_alloc when miniz or the failure string grows.
    bool add(const archive::entry &item);

    /// Finalizes the central directory and closes the staged file.
    bool finish();

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::platform::archive::detail

#endif // MANOTETE_ENGINE_PLATFORM_ZIP_CONTAINER_WRITER_H
