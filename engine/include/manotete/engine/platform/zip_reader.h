#ifndef MANOTETE_ENGINE_PLATFORM_ZIP_READER_H
#define MANOTETE_ENGINE_PLATFORM_ZIP_READER_H

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace manotete::engine::platform::archive {
struct entry;
}

namespace manotete::engine::platform::archive::detail {
/// Bounded random-access reader over one ZIP file on disk.
class zip_reader {
  public:
    explicit zip_reader(const std::string &path);
    ~zip_reader();

    zip_reader(const zip_reader &) = delete;
    zip_reader &operator=(const zip_reader &) = delete;
    zip_reader(zip_reader &&) = delete;
    zip_reader &operator=(zip_reader &&) = delete;

    [[nodiscard]] bool valid() const;
    [[nodiscard]] std::uint64_t size() const;

    bool seek(std::uint64_t position);
    bool read(void *data, std::size_t size);

    /// Reads all entries of a ZIP file on disk into `entries`.
    /// @throws std::bad_alloc when entry buffers grow.
    static bool read_zip(const std::string &path,
                         std::vector<archive::entry> &entries);

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::platform::archive::detail

#endif // MANOTETE_ENGINE_PLATFORM_ZIP_READER_H
