#ifndef MANOTETE_ENGINE_PLATFORM_ZIP_CONTAINER_READER_H
#define MANOTETE_ENGINE_PLATFORM_ZIP_CONTAINER_READER_H

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace manotete::engine::platform::archive::detail {
class zip_reader;

/// Streams one on-disk archive through miniz, so entry data is read chunk by
/// chunk while miniz keeps its own central-directory bookkeeping. One instance
/// lives per reading call rather than on the reader, because the recording
/// library may unpack several packages on different worker threads at once.
class zip_container_reader {
  public:
    /// The central-directory numbers of one entry, mirrored out of miniz so the
    /// checks around them stay written on plain numbers.
    struct entry_record {
        std::uint64_t uncompressed_size = 0;
        std::uint64_t compressed_size = 0;
        std::uint64_t local_header_offset = 0;
        std::uint16_t bit_flag = 0;
        std::uint16_t method = 0;
        bool encrypted = false;
    };

    /// One extraction's entry index and the uncompressed size its central
    /// directory record promised, bundled so the two numbers cannot be swapped.
    struct extract_request {
        std::uint32_t index = 0;
        std::uint64_t expected_size = 0;
    };

    /// @throws std::bad_alloc when the archive state cannot be allocated.
    explicit zip_container_reader(zip_reader &source);

    ~zip_container_reader();

    zip_container_reader(const zip_container_reader &) = delete;
    zip_container_reader &operator=(const zip_container_reader &) = delete;
    zip_container_reader(zip_container_reader &&) = delete;
    zip_container_reader &operator=(zip_container_reader &&) = delete;

    [[nodiscard]] bool valid() const;

    /// The entry count the central directory declares.
    [[nodiscard]] std::uint32_t count();

    /// Fills `out` from the central directory record of entry `index`.
    bool stat(std::uint32_t index, entry_record &out);

    /// Reads the full stored name; miniz truncates the copy in its file stat at
    /// 511 bytes, so long paths have to come from here.
    /// @throws std::bad_alloc when the string grows.
    bool name(std::uint32_t index, std::string &out);

    /// Confirms the local header still leads to the same entry the central
    /// directory described: same signature, method and name, no encryption, and
    /// a payload that stays inside the file.
    /// @throws std::bad_alloc when a string grows.
    bool local_header_matches(const entry_record &record,
                              std::string_view expected_name);

    /// Inflates one whole entry into `out`, which miniz bounds against the
    /// central directory's uncompressed size and CRC.
    /// @throws std::bad_alloc when the vector grows.
    bool extract(const extract_request &request,
                 std::vector<std::uint8_t> &out);

  private:
    /// One extraction's destination and its declared output ceiling, so the
    /// callback can never append more than the central directory promised.
    struct extract_sink {
        std::vector<std::uint8_t> *bytes = nullptr;
        std::uint64_t limit = 0;
        std::uint64_t written = 0;
    };

    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::platform::archive::detail

#endif // MANOTETE_ENGINE_PLATFORM_ZIP_CONTAINER_READER_H
