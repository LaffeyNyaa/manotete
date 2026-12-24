#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <ios>
#include <span>
#include <string>
#include <vector>

#include <zlib.h>

#include "manotete/engine/core/bytes.h"
#include "manotete/engine/platform/archive.h"
#include "manotete/engine/platform/archive_format.h"
#include "manotete/engine/platform/failure_queue.h"
#include "manotete/engine/platform/file.h"

namespace manotete::engine::platform::archive::detail {
namespace {
constexpr std::uint16_t flag_utf8 = 0x0800;
constexpr std::uint16_t flag_data_descriptor = 0x0008;

constexpr std::uint32_t descriptor_signature = 0x08074b50;

constexpr std::uint32_t max_u16 = 0xFFFFU;
constexpr std::uint32_t max_u32 = 0xFFFFFFFFU;

struct zip_file_writer {
    explicit zip_file_writer(const std::string &path)
        : stream(file::file_io::native_path(path), std::ios::binary) {}

    zip_file_writer(const zip_file_writer &) = delete;
    zip_file_writer &operator=(const zip_file_writer &) = delete;
    zip_file_writer(zip_file_writer &&) = delete;
    zip_file_writer &operator=(zip_file_writer &&) = delete;
    ~zip_file_writer() = default;

    [[nodiscard]] bool valid() const { return stream.good(); }

    bool write(const void *data, std::size_t size) {
        stream.write(static_cast<const char *>(data),
                     static_cast<std::streamsize>(size));

        if (!stream.good()) {
            return false;
        }

        write_position += size;
        return true;
    }

    [[nodiscard]] std::uint64_t position() const { return write_position; }

    bool finish() {
        stream.close();
        return !stream.fail();
    }

    std::ofstream stream;
    std::uint64_t write_position = 0;
};

struct central_record {
    std::uint32_t crc;
    std::uint32_t compressed_size;
    std::uint32_t uncompressed_size;
    std::uint32_t local_offset;
    std::string name;
};

/// What compressing one entry yields. The size stays wider than the ZIP field
/// so an oversized entry reads as a rejected length, never as a wrapped one.
struct compressed_entry {
    std::uint32_t crc;
    std::uint64_t compressed_size;
};

struct zip_writer_helpers {
    static void append_u16(std::vector<std::uint8_t> &bytes,
                           std::uint16_t value) {
        const std::size_t offset = bytes.size();
        bytes.resize(offset + 2);

        core::bytes::put_u16_le(
            std::span<std::uint8_t>{bytes}.subspan(offset, 2).data(), value);
    }

    static void append_u32(std::vector<std::uint8_t> &bytes,
                           std::uint32_t value) {
        const std::size_t offset = bytes.size();
        bytes.resize(offset + 4);

        core::bytes::put_u32_le(
            std::span<std::uint8_t>{bytes}.subspan(offset, 4).data(), value);
    }

    static void put_u16_at(std::span<std::uint8_t> bytes, std::size_t offset,
                           std::uint16_t value) {
        core::bytes::put_u16_le(bytes.subspan(offset, 2).data(), value);
    }

    static void put_u32_at(std::span<std::uint8_t> bytes, std::size_t offset,
                           std::uint32_t value) {
        core::bytes::put_u32_le(bytes.subspan(offset, 4).data(), value);
    }

    /// Streams one freshly produced deflate block to the writer, refusing to
    /// cross the 32-bit size ceiling a local data descriptor can record.
    /// @throws std::bad_alloc when a container or string grows.
    static bool emit_chunk(zip_file_writer &writer, compressed_entry &outcome,
                           const std::vector<std::uint8_t> &output,
                           std::size_t produced) {
        if (produced == 0) {
            return true;
        }

        if (outcome.compressed_size + produced > max_u32) {
            outcome.compressed_size = static_cast<std::uint64_t>(max_u32) + 1;
            return false;
        }

        if (!writer.write(output.data(), produced)) {
            return false;
        }

        outcome.compressed_size += produced;

        return true;
    }

    /// zlib's z_stream only exposes a non-const Bytef* input pointer, so
    /// feeding it a read-only chunk has to cross the const boundary at this one
    /// seam.
    static Bytef *deflate_input(const core::const_byte_span chunk) {
        return std::bit_cast<Bytef *>(
            std::bit_cast<std::uintptr_t>(chunk.data()));
    }

    static bool compress_entry(zip_file_writer &writer,
                               const core::const_byte_span data,
                               compressed_entry &outcome) {
        z_stream stream{};

        if (deflateInit2(&stream, Z_DEFAULT_COMPRESSION, Z_DEFLATED, -MAX_WBITS,
                         8, Z_DEFAULT_STRATEGY) != Z_OK) {
            return false;
        }

        std::vector<std::uint8_t> output(chunk_size);
        outcome.crc = crc32(0L, Z_NULL, 0);
        outcome.compressed_size = 0;
        bool ok = true;

        std::size_t offset = 0;

        while (ok && offset < data.size()) {
            const std::size_t take =
                std::min<std::size_t>(data.size() - offset, chunk_size);

            stream.next_in = deflate_input(data.subspan(offset, take));

            stream.avail_in = static_cast<uInt>(take);

            outcome.crc =
                crc32(outcome.crc, stream.next_in, static_cast<uInt>(take));

            offset += take;

            bool again = true;

            while (again) {
                stream.next_out = output.data();
                stream.avail_out = static_cast<uInt>(output.size());
                const int status = deflate(&stream, Z_NO_FLUSH);

                if (status != Z_OK && status != Z_BUF_ERROR) {
                    ok = false;
                    break;
                }

                if (!emit_chunk(writer, outcome, output,
                                output.size() - stream.avail_out)) {
                    ok = false;
                    break;
                }

                again = status != Z_BUF_ERROR &&
                        (stream.avail_in > 0 || stream.avail_out == 0);
            }
        }

        while (ok) {
            stream.next_out = output.data();
            stream.avail_out = static_cast<uInt>(output.size());
            const int status = deflate(&stream, Z_FINISH);

            if (status != Z_OK && status != Z_STREAM_END) {
                ok = false;
                break;
            }

            if (!emit_chunk(writer, outcome, output,
                            output.size() - stream.avail_out)) {
                ok = false;
                break;
            }

            if (status == Z_STREAM_END) {
                break;
            }
        }

        deflateEnd(&stream);
        return ok;
    }

    static void append_common_fields(std::vector<std::uint8_t> &header) {
        append_u16(header, 20);
        append_u16(header, flag_utf8 | flag_data_descriptor);
        append_u16(header, method_deflated);
        append_u16(header, 0);
        append_u16(header, 0x0021);
    }

    static bool write_header(zip_file_writer &writer,
                             std::vector<std::uint8_t> &header,
                             const std::string &name) {
        header.insert(header.end(), name.begin(), name.end());
        return writer.write(header.data(), header.size());
    }

    static bool write_local_header(zip_file_writer &writer, const entry &item) {
        std::vector<std::uint8_t> header;
        header.reserve(local_header_length + item.name.size());

        append_u32(header, local_header_signature);
        append_common_fields(header);
        append_u32(header, 0);
        append_u32(header, 0);
        append_u32(header, 0);
        append_u16(header, static_cast<std::uint16_t>(item.name.size()));
        append_u16(header, 0);
        return write_header(writer, header, item.name);
    }

    static bool write_central_header(zip_file_writer &writer,
                                     const central_record &record) {
        std::vector<std::uint8_t> header;
        header.reserve(central_header_length + record.name.size());

        append_u32(header, central_header_signature);
        append_u16(header, 20);
        append_common_fields(header);
        append_u32(header, record.crc);
        append_u32(header, record.compressed_size);
        append_u32(header, record.uncompressed_size);
        append_u16(header, static_cast<std::uint16_t>(record.name.size()));
        append_u16(header, 0);
        append_u16(header, 0);
        append_u16(header, 0);
        append_u16(header, 0);
        append_u32(header, 0);
        append_u32(header, record.local_offset);
        return write_header(writer, header, record.name);
    }

    /// Writes one entry's local header, deflated body and data descriptor, and
    /// records its central-directory entry, setting `failure` on any problem.
    /// @throws std::bad_alloc when a container or string grows.
    static bool write_local_entry(zip_file_writer &writer, const entry &item,
                                  std::vector<central_record> &records,
                                  std::string &failure) {
        if (item.name.empty() || item.name.size() > max_u16) {
            failure = "invalid archive entry name: " + item.name;
            return false;
        }

        if (item.bytes.size() > max_u32) {
            failure = "entry exceeds 4 GiB, ZIP64 is unsupported: " + item.name;
            return false;
        }

        const std::uint64_t local_offset = writer.position();

        if (local_offset > max_u32) {
            failure = "archive exceeds 4 GiB, ZIP64 is unsupported";
            return false;
        }

        if (!write_local_header(writer, item)) {
            failure = "write local header: " + item.name;
            return false;
        }

        compressed_entry outcome{.crc = 0, .compressed_size = 0};

        if (!compress_entry(writer, std::as_bytes(std::span{item.bytes}),
                            outcome)) {
            failure =
                outcome.compressed_size > max_u32
                    ? "compressed entry exceeds 4 GiB, ZIP64 is unsupported: " +
                          item.name
                    : "compress entry: " + item.name;

            return false;
        }

        std::array<std::uint8_t, 16> descriptor{};
        const std::span<std::uint8_t> bytes{descriptor};
        put_u32_at(bytes, 0, descriptor_signature);
        put_u32_at(bytes, 4, outcome.crc);

        put_u32_at(bytes, 8,
                   static_cast<std::uint32_t>(outcome.compressed_size));

        put_u32_at(bytes, 12, static_cast<std::uint32_t>(item.bytes.size()));

        if (!writer.write(descriptor.data(), descriptor.size())) {
            failure = "write data descriptor: " + item.name;
            return false;
        }

        records.push_back({
            .crc = outcome.crc,
            .compressed_size =
                static_cast<std::uint32_t>(outcome.compressed_size),
            .uncompressed_size = static_cast<std::uint32_t>(item.bytes.size()),
            .local_offset = static_cast<std::uint32_t>(local_offset),
            .name = item.name,
        });

        return true;
    }

    /// Emits every central-directory header and the end-of-central-directory
    /// record, setting `failure` on the first write that cannot complete.
    /// @throws std::bad_alloc when a container or string grows.
    static void
    write_central_directory(zip_file_writer &writer,
                            const std::vector<central_record> &records,
                            std::string &failure) {
        const std::uint64_t central_offset = writer.position();

        if (central_offset > max_u32) {
            failure = "archive exceeds 4 GiB, ZIP64 is unsupported";
            return;
        }

        if (records.size() > max_u16) {
            failure = "too many archive entries, ZIP64 is unsupported";
            return;
        }

        for (const central_record &record : records) {
            if (!write_central_header(writer, record)) {
                failure = "write central directory: " + record.name;
                return;
            }
        }

        const std::uint64_t central_size = writer.position() - central_offset;

        if (central_size > max_u32) {
            failure = "central directory exceeds 4 GiB, ZIP64 is unsupported";
            return;
        }

        std::array<std::uint8_t, eocd_length> eocd{};
        const std::span<std::uint8_t> bytes{eocd};
        const auto count = static_cast<std::uint16_t>(records.size());
        put_u32_at(bytes, 0, eocd_signature);
        put_u16_at(bytes, 8, count);
        put_u16_at(bytes, 10, count);
        put_u32_at(bytes, 12, static_cast<std::uint32_t>(central_size));
        put_u32_at(bytes, 16, static_cast<std::uint32_t>(central_offset));

        if (!writer.write(eocd.data(), eocd.size())) {
            failure = "write end of central directory";
        }
    }
};
} // namespace

bool zip_writer::write_zip(const std::string &path,
                           const std::vector<entry> &entries) {
    zip_file_writer writer(path);

    if (!writer.valid()) {
        file::failure_queue::record_failure(
            file::file_operation::Write, path,
            "cannot create archive for writing");

        return false;
    }

    std::vector<central_record> records;
    records.reserve(entries.size());
    std::string failure;

    for (const entry &item : entries) {
        if (!zip_writer_helpers::write_local_entry(writer, item, records,
                                                   failure)) {
            break;
        }
    }

    if (failure.empty()) {
        zip_writer_helpers::write_central_directory(writer, records, failure);
    }

    if (!writer.finish() && failure.empty()) {
        failure = "close archive";
    }

    if (!failure.empty()) {
        file::failure_queue::record_failure(file::file_operation::Write, path,
                                            failure);

        return false;
    }

    return true;
}
} // namespace manotete::engine::platform::archive::detail
