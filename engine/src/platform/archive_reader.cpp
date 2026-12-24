#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <ios>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <zlib.h>

#include "manotete/engine/core/bytes.h"
#include "manotete/engine/core/utf8.h"
#include "manotete/engine/platform/archive.h"
#include "manotete/engine/platform/archive_format.h"
#include "manotete/engine/platform/file.h"

namespace manotete::engine::platform::archive::detail {
namespace {
struct zip_file_reader {
    explicit zip_file_reader(const std::string &path)
        : stream(file::file_io::native_path(path), std::ios::binary) {
        if (!stream.good()) {
            return;
        }

        stream.seekg(0, std::ios::end);

        if (!stream.good()) {
            return;
        }

        const std::streampos end = stream.tellg();

        if (end < std::streampos(0)) {
            return;
        }

        file_size =
            static_cast<std::uint64_t>(static_cast<std::streamoff>(end));

        opened = true;
    }

    zip_file_reader(const zip_file_reader &) = delete;
    zip_file_reader &operator=(const zip_file_reader &) = delete;
    zip_file_reader(zip_file_reader &&) = delete;
    zip_file_reader &operator=(zip_file_reader &&) = delete;
    ~zip_file_reader() = default;

    [[nodiscard]] bool valid() const { return opened; }

    [[nodiscard]] std::uint64_t size() const { return file_size; }

    bool seek(std::uint64_t position) {
        if (position > file_size) {
            return false;
        }

        stream.clear();
        stream.seekg(static_cast<std::streamoff>(position), std::ios::beg);

        if (!stream.good()) {
            return false;
        }

        cursor = position;
        return true;
    }

    bool read(void *data, std::size_t size) {
        if (size > file_size - cursor) {
            return false;
        }

        stream.read(static_cast<char *>(data),
                    static_cast<std::streamsize>(size));

        if (stream.gcount() != static_cast<std::streamsize>(size)) {
            return false;
        }

        cursor += size;
        return true;
    }

    std::ifstream stream;
    std::uint64_t file_size = 0;
    std::uint64_t cursor = 0;
    bool opened = false;
};

constexpr std::uint64_t eocd_search_window =
    eocd_length + static_cast<std::uint64_t>(0xFFFFU);

/// A real package stays far below the 2 GiB that the recording library keeps
/// across all recordings, so a legitimate export never approaches this bound.
constexpr std::uint64_t max_uncompressed_bytes =
    2ULL * 1024ULL * 1024ULL * 1024ULL;

/// Even a marathon session writes one voice file per utterance plus one file
/// per used asset, so this half of the ZIP format's 65535-entry ceiling stays
/// far above any real package while it still bounds a crafted central
/// directory.
constexpr std::uint32_t max_entries = 32768;

/// The windows one archive read reuses for every entry it walks, so a package
/// holding thousands of files pays for them once instead of twice per entry.
/// They stay on the reading call's stack rather than in the reader, because the
/// recording library may unpack several packages on different worker threads
/// at the same time.
struct unpack_scratch {
    std::vector<std::uint8_t> input;
    std::vector<std::uint8_t> output;
};

/// The two sizes one central-directory entry declares. Kept together because
/// they are the same width and only their mismatch, never a swap, exposes that
/// the pair was read in the wrong order.
struct entry_sizes {
    std::uint32_t compressed = 0;
    std::uint32_t uncompressed = 0;
};

/// The remaining central-directory window a single entry is parsed against:
/// its start cursor and the offset just past the directory. Bundled so the two
/// same-typed offsets can never be passed in the wrong order.
struct central_window {
    std::uint64_t cursor = 0;
    std::uint64_t central_end = 0;
};

/// Everything read_zip needs from one central-directory header to fetch and
/// validate the entry it describes.
struct central_info {
    entry_sizes sizes;
    std::uint32_t expected_crc = 0;
    std::uint64_t local_offset = 0;
    std::uint64_t header_end = 0;
    std::string name;
    std::uint16_t method = 0;
};

struct zip_reader_helpers {
    /// Fixed-offset header reads: a span bounds the window so no raw offset
    /// arithmetic ever reaches the parsed buffer.
    static std::uint16_t u16_at(const std::span<const std::uint8_t> bytes,
                                std::size_t offset) {
        return core::get_u16_le(bytes.subspan(offset, 2).data());
    }

    static std::uint32_t u32_at(const std::span<const std::uint8_t> bytes,
                                std::size_t offset) {
        return core::get_u32_le(bytes.subspan(offset, 4).data());
    }

    /// Rejects malformed names before they reach the game's path handling; a
    /// real U+FFFD is three bytes and decodes to the same code point, so only
    /// the one-byte replacement marks a broken sequence.
    static bool valid_utf8(std::string_view value) {
        std::size_t offset = 0;

        while (offset < value.size()) {
            const core::utf8_codepoint decoded =
                core::utf8_decode(value, offset);

            if (decoded.code == U'\uFFFD' && decoded.length == 1) {
                return false;
            }

            offset += decoded.length;
        }

        return true;
    }

    /// Grows a window to one chunk and never shrinks it, so the entry loop
    /// below keeps paying nothing after the first entry and nothing relies on
    /// the stale content of an earlier entry.
    /// @throws std::bad_alloc when a container or string grows.
    static void require_chunk(std::vector<std::uint8_t> &buffer) {
        if (buffer.size() < chunk_size) {
            buffer.resize(chunk_size);
        }
    }

    /// Copies a STORED entry straight through, validating its CRC, for a caller
    /// that has already cleared `bytes` and seeded `crc`.
    /// @throws std::bad_alloc when a container or string grows.
    static bool inflate_stored(zip_file_reader &reader, entry_sizes sizes,
                               unpack_scratch &scratch,
                               std::vector<std::uint8_t> &bytes,
                               std::uint32_t &crc) {
        if (sizes.compressed != sizes.uncompressed) {
            return false;
        }

        require_chunk(scratch.input);
        std::uint32_t remaining = sizes.compressed;

        while (remaining > 0) {
            const auto take = static_cast<std::size_t>(
                std::min<std::uint32_t>(remaining, chunk_size));

            if (!reader.read(scratch.input.data(), take)) {
                return false;
            }

            crc = crc32(crc, scratch.input.data(), static_cast<uInt>(take));

            bytes.insert(bytes.end(), scratch.input.begin(),
                         scratch.input.begin() +
                             static_cast<std::ptrdiff_t>(take));

            remaining -= static_cast<std::uint32_t>(take);
        }

        return true;
    }

    static bool inflate_entry(zip_file_reader &reader, std::uint16_t method,
                              entry_sizes sizes, unpack_scratch &scratch,
                              std::vector<std::uint8_t> &bytes,
                              std::uint32_t &crc) {
        bytes.clear();

        bytes.reserve(static_cast<std::size_t>(
            std::min<std::uint64_t>(sizes.uncompressed, chunk_size)));

        crc = crc32(0L, Z_NULL, 0);

        if (method == method_stored) {
            return inflate_stored(reader, sizes, scratch, bytes, crc);
        }

        z_stream stream{};

        if (inflateInit2(&stream, -MAX_WBITS) != Z_OK) {
            return false;
        }

        require_chunk(scratch.input);
        require_chunk(scratch.output);
        std::uint32_t remaining = sizes.compressed;
        bool ok = true;
        bool finished = false;

        while (ok && remaining > 0 && !finished) {
            const auto take = static_cast<std::size_t>(
                std::min<std::uint32_t>(remaining, chunk_size));

            if (!reader.read(scratch.input.data(), take)) {
                ok = false;
                break;
            }

            remaining -= static_cast<std::uint32_t>(take);
            stream.next_in = scratch.input.data();
            stream.avail_in = static_cast<uInt>(take);

            while (ok) {
                stream.next_out = scratch.output.data();
                stream.avail_out = static_cast<uInt>(scratch.output.size());
                const int status = inflate(&stream, Z_NO_FLUSH);

                if (status != Z_OK && status != Z_STREAM_END &&
                    status != Z_BUF_ERROR) {
                    ok = false;
                    break;
                }

                const std::size_t produced =
                    scratch.output.size() - stream.avail_out;

                if (bytes.size() + produced > sizes.uncompressed) {
                    ok = false;
                    break;
                }

                crc = crc32(crc, scratch.output.data(),
                            static_cast<uInt>(produced));

                bytes.insert(bytes.end(), scratch.output.begin(),
                             scratch.output.begin() +
                                 static_cast<std::ptrdiff_t>(produced));

                if (status == Z_STREAM_END) {
                    finished = true;
                    break;
                }

                if (status == Z_BUF_ERROR ||
                    (stream.avail_in == 0 && stream.avail_out > 0)) {
                    break;
                }
            }
        }

        inflateEnd(&stream);
        return ok && finished;
    }

    static std::optional<std::uint64_t> find_eocd(zip_file_reader &reader) {
        const std::uint64_t size = reader.size();

        if (size < eocd_length) {
            return std::nullopt;
        }

        const std::uint64_t window =
            std::min<std::uint64_t>(size, eocd_search_window);

        const std::uint64_t start = size - window;
        std::vector<std::uint8_t> tail(static_cast<std::size_t>(window));

        if (!reader.seek(start) || !reader.read(tail.data(), tail.size())) {
            return std::nullopt;
        }

        const std::span<const std::uint8_t> bytes{tail};

        for (std::size_t index = tail.size(); index >= eocd_length; --index) {
            const std::size_t candidate = index - eocd_length;

            if (u32_at(bytes, candidate) != eocd_signature) {
                continue;
            }

            const std::uint16_t comment_length = u16_at(bytes, candidate + 20);

            if (start + candidate + eocd_length + comment_length == size) {
                return start + candidate;
            }
        }

        return std::nullopt;
    }

    /// Parses and sanity-checks one central-directory header, refusing
    /// encrypted, unknown-method or over-budget entries and reading its stored
    /// name.
    /// @throws std::bad_alloc when a container or string grows.
    static bool read_central_entry(zip_file_reader &reader,
                                   central_window window,
                                   std::uint64_t &total_uncompressed,
                                   central_info &out) {
        std::array<std::uint8_t, central_header_length> central{};

        if (window.cursor + central_header_length > window.central_end ||
            !reader.seek(window.cursor) ||
            !reader.read(central.data(), central_header_length)) {
            return false;
        }

        if (core::get_u32_le(central.data()) != central_header_signature) {
            return false;
        }

        const std::span<const std::uint8_t> bytes{central};
        const std::uint16_t flags = u16_at(bytes, 8);
        const std::uint16_t name_length = u16_at(bytes, 28);
        const std::uint16_t extra_length = u16_at(bytes, 30);
        const std::uint16_t comment_length = u16_at(bytes, 32);

        out.method = u16_at(bytes, 10);
        out.expected_crc = u32_at(bytes, 16);
        out.local_offset = u32_at(bytes, 42);

        out.sizes = entry_sizes{
            .compressed = u32_at(bytes, 20),
            .uncompressed = u32_at(bytes, 24),
        };

        if ((flags & flag_encrypted) != 0 ||
            (out.method != method_stored && out.method != method_deflated) ||
            name_length == 0) {
            return false;
        }

        total_uncompressed += out.sizes.uncompressed;

        if (total_uncompressed > max_uncompressed_bytes) {
            return false;
        }

        out.header_end = window.cursor + central_header_length + name_length +
                         static_cast<std::uint64_t>(extra_length) +
                         comment_length;

        if (out.header_end > window.central_end) {
            return false;
        }

        out.name = std::string(name_length, '\0');

        if (!reader.read(out.name.data(), name_length)) {
            return false;
        }

        return valid_utf8(out.name) && out.name.find('\0') == std::string::npos;
    }

    /// Reads and validates the matching local header, then inflates the entry
    /// body and checks its CRC against the central directory.
    /// @throws std::bad_alloc when a container or string grows.
    static bool read_local_and_inflate(zip_file_reader &reader,
                                       central_info &info,
                                       unpack_scratch &scratch, entry &out) {
        const std::uint64_t local = info.local_offset;
        std::array<std::uint8_t, local_header_length> local_header{};

        if (local + local_header_length > reader.size() ||
            !reader.seek(local) ||
            !reader.read(local_header.data(), local_header_length)) {
            return false;
        }

        if (core::get_u32_le(local_header.data()) != local_header_signature) {
            return false;
        }

        const std::span<const std::uint8_t> fields{local_header};
        const std::uint16_t local_flags = u16_at(fields, 6);
        const std::uint16_t local_method = u16_at(fields, 8);
        const std::uint16_t local_name_length = u16_at(fields, 26);
        const std::uint16_t local_extra_length = u16_at(fields, 28);

        const std::uint64_t data_offset = local + local_header_length +
                                          local_name_length +
                                          local_extra_length;

        if ((local_flags & flag_encrypted) != 0 ||
            local_method != info.method ||
            local_name_length != info.name.size() ||
            data_offset + info.sizes.compressed > reader.size()) {
            return false;
        }

        std::string local_name(local_name_length, '\0');

        if (!reader.read(local_name.data(), local_name_length) ||
            local_name != info.name) {
            return false;
        }

        if (!reader.seek(data_offset)) {
            return false;
        }

        std::vector<std::uint8_t> bytes;
        std::uint32_t actual_crc = 0;

        if (!inflate_entry(reader, info.method, info.sizes, scratch, bytes,
                           actual_crc) ||
            actual_crc != info.expected_crc ||
            bytes.size() != info.sizes.uncompressed) {
            return false;
        }

        out.name = std::move(info.name);
        out.bytes = std::move(bytes);

        return true;
    }
};
} // namespace

bool zip_reader::read_zip(const std::string &path,
                          std::vector<entry> &entries) {
    zip_file_reader reader(path);

    if (!reader.valid()) {
        return false;
    }

    const std::optional<std::uint64_t> eocd_offset =
        zip_reader_helpers::find_eocd(reader);

    if (!eocd_offset.has_value()) {
        return false;
    }

    std::array<std::uint8_t, eocd_length> eocd{};

    if (!reader.seek(*eocd_offset) || !reader.read(eocd.data(), eocd_length)) {
        return false;
    }

    const std::span<const std::uint8_t> bytes{eocd};
    const std::uint16_t disk = zip_reader_helpers::u16_at(bytes, 4);
    const std::uint16_t central_disk = zip_reader_helpers::u16_at(bytes, 6);
    const std::uint16_t entries_on_disk = zip_reader_helpers::u16_at(bytes, 8);
    const std::uint16_t entries_total = zip_reader_helpers::u16_at(bytes, 10);
    const std::uint32_t central_size = zip_reader_helpers::u32_at(bytes, 12);
    const std::uint32_t central_offset = zip_reader_helpers::u32_at(bytes, 16);

    if (disk != 0 || central_disk != 0 || entries_on_disk != entries_total) {
        return false;
    }

    const std::uint64_t central_end =
        static_cast<std::uint64_t>(central_offset) + central_size;

    if (entries_total > max_entries || central_end > *eocd_offset) {
        return false;
    }

    entries.reserve(entries.size() + entries_total);

    std::uint64_t total_uncompressed = 0;
    std::uint64_t cursor = central_offset;
    unpack_scratch scratch;

    for (std::uint16_t index = 0; index < entries_total; ++index) {
        central_info info;

        if (!zip_reader_helpers::read_central_entry(
                reader, {.cursor = cursor, .central_end = central_end},
                total_uncompressed, info)) {
            return false;
        }

        entry built;

        if (!zip_reader_helpers::read_local_and_inflate(reader, info, scratch,
                                                        built)) {
            return false;
        }

        entries.push_back(std::move(built));
        cursor = info.header_end;
    }

    return true;
}
} // namespace manotete::engine::platform::archive::detail

namespace manotete::engine::platform::archive {
namespace {
constexpr std::size_t raw_chunk = 16384;

struct inflate_helpers {
    static Bytef *writable_input(core::const_byte_span source) {
        return std::bit_cast<Bytef *>(
            std::bit_cast<std::uintptr_t>(source.data()));
    }
};

/// One raw zlib transfer: the stream, its single output window and the input
/// wiring both directions share, so inflate and deflate keep the same chunk
/// size and zlib always shuts down through the destructor.
struct raw_zlib {
    raw_zlib() = default;

    raw_zlib(const raw_zlib &) = delete;
    raw_zlib &operator=(const raw_zlib &) = delete;
    raw_zlib(raw_zlib &&) = delete;
    raw_zlib &operator=(raw_zlib &&) = delete;

    ~raw_zlib() {
        if (!started) {
            return;
        }

        if (deflating) {
            deflateEnd(&stream);
        } else {
            inflateEnd(&stream);
        }
    }

    bool start_inflate(core::const_byte_span source) {
        if (inflateInit2(&stream, -MAX_WBITS) != Z_OK) {
            return false;
        }

        started = true;
        attach(source);
        return true;
    }

    bool start_deflate(core::const_byte_span source) {
        if (deflateInit2(&stream, Z_BEST_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8,
                         Z_DEFAULT_STRATEGY) != Z_OK) {
            return false;
        }

        deflating = true;
        started = true;
        attach(source);
        return true;
    }

    /// Runs one zlib step into the output window and reports how many bytes it
    /// produced beside the returned status.
    int step(int flush, std::size_t &produced) {
        stream.next_out = chunk.data();
        stream.avail_out = static_cast<uInt>(chunk.size());

        const int status =
            deflating ? deflate(&stream, flush) : inflate(&stream, flush);

        produced = chunk.size() - stream.avail_out;
        return status;
    }

    void attach(core::const_byte_span source) {
        stream.next_in = inflate_helpers::writable_input(source);
        stream.avail_in = static_cast<uInt>(source.size());
    }

    z_stream stream{};
    std::array<std::uint8_t, raw_chunk> chunk{};
    bool deflating = false;
    bool started = false;
};
} // namespace

bool archive_io::raw_inflate(core::const_byte_span source,
                             std::size_t expected_size,
                             std::vector<std::uint8_t> &out) {
    out.clear();

    if (source.empty()) {
        return expected_size == 0;
    }

    out.reserve(expected_size);
    raw_zlib pump;

    if (!pump.start_inflate(source)) {
        return false;
    }

    bool finished = false;

    while (!finished) {
        std::size_t produced = 0;
        const int status = pump.step(Z_NO_FLUSH, produced);

        if (status != Z_OK && status != Z_STREAM_END) {
            return false;
        }

        if (out.size() + produced > expected_size) {
            return false;
        }

        const std::span<const std::uint8_t> window =
            std::span{pump.chunk.data(), produced};

        out.insert(out.end(), window.begin(), window.end());

        finished = status == Z_STREAM_END;

        if (!finished && pump.stream.avail_in == 0 &&
            pump.stream.avail_out > 0) {
            return false;
        }
    }

    return out.size() == expected_size;
}

bool archive_io::raw_deflate(core::const_byte_span source,
                             std::vector<std::uint8_t> &out) {
    out.clear();
    raw_zlib pump;

    if (!pump.start_deflate(source)) {
        return false;
    }

    for (;;) {
        std::size_t produced = 0;
        const int status = pump.step(Z_FINISH, produced);

        if (status != Z_OK && status != Z_BUF_ERROR && status != Z_STREAM_END) {
            return false;
        }

        const std::span<const std::uint8_t> window =
            std::span{pump.chunk.data(), produced};

        out.insert(out.end(), window.begin(), window.end());

        if (status == Z_STREAM_END) {
            return true;
        }
    }
}
} // namespace manotete::engine::platform::archive
