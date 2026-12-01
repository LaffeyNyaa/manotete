#include "mano/engine/platform/archive.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ios>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <zlib.h>

#include "mano/engine/platform/file.h"

#include "file_failure.h"

namespace mano::engine::platform::archive {

namespace {

namespace fs = std::filesystem;

constexpr unsigned chunk_size = 1u << 20;

constexpr std::uint16_t flag_utf8 = 0x0800;
constexpr std::uint16_t flag_data_descriptor = 0x0008;
constexpr std::uint16_t flag_encrypted = 0x0001;
constexpr std::uint16_t method_stored = 0;
constexpr std::uint16_t method_deflated = 8;

constexpr std::uint32_t local_header_signature = 0x04034b50;
constexpr std::uint32_t central_header_signature = 0x02014b50;
constexpr std::uint32_t descriptor_signature = 0x08074b50;
constexpr std::uint32_t eocd_signature = 0x06054b50;

constexpr std::uint32_t max_u16 = 0xFFFFu;
constexpr std::uint32_t max_u32 = 0xFFFFFFFFu;
constexpr std::size_t eocd_length = 22;

constexpr std::uint64_t eocd_search_window =
    eocd_length + static_cast<std::uint64_t>(max_u16);

constexpr std::size_t local_header_length = 30;
constexpr std::size_t central_header_length = 46;

void append_u16(std::vector<std::uint8_t> &bytes, std::uint16_t value) {
    bytes.push_back(static_cast<std::uint8_t>(value & 0xFFu));
    bytes.push_back(static_cast<std::uint8_t>((value >> 8) & 0xFFu));
}

void append_u32(std::vector<std::uint8_t> &bytes, std::uint32_t value) {
    append_u16(bytes, static_cast<std::uint16_t>(value & 0xFFFFu));
    append_u16(bytes, static_cast<std::uint16_t>(value >> 16));
}

std::uint16_t load_u16(const std::uint8_t *bytes) {
    return static_cast<std::uint16_t>(
        static_cast<std::uint16_t>(bytes[0]) |
        (static_cast<std::uint16_t>(bytes[1]) << 8));
}

std::uint32_t load_u32(const std::uint8_t *bytes) {
    return static_cast<std::uint32_t>(bytes[0]) |
           (static_cast<std::uint32_t>(bytes[1]) << 8) |
           (static_cast<std::uint32_t>(bytes[2]) << 16) |
           (static_cast<std::uint32_t>(bytes[3]) << 24);
}

bool valid_utf8(const std::string &value) {
    std::size_t offset = 0;

    while (offset < value.size()) {
        const auto lead = static_cast<std::uint8_t>(value[offset]);

        if (lead < 0x80) {
            ++offset;
            continue;
        }

        unsigned extra = 0;
        std::uint32_t code = 0;

        if ((lead & 0xE0) == 0xC0) {
            extra = 1;
            code = lead & 0x1Fu;
        } else if ((lead & 0xF0) == 0xE0) {
            extra = 2;
            code = lead & 0x0Fu;
        } else if ((lead & 0xF8) == 0xF0) {
            extra = 3;
            code = lead & 0x07u;
        } else {
            return false;
        }

        if (offset + extra >= value.size()) {
            return false;
        }

        for (unsigned index = 1; index <= extra; ++index) {
            const auto part = static_cast<std::uint8_t>(value[offset + index]);

            if ((part & 0xC0) != 0x80) {
                return false;
            }

            code = (code << 6) | (part & 0x3Fu);
        }

        if ((extra == 1 && code < 0x80) || (extra == 2 && code < 0x800) ||
            (extra == 3 && code < 0x10000) || code > 0x10FFFF ||
            (code >= 0xD800 && code <= 0xDFFF)) {
            return false;
        }

        offset += extra + 1;
    }

    return true;
}

class zip_writer {
  public:
    explicit zip_writer(const std::string &path)
        : stream_(file::native_path(path), std::ios::binary) {}

    zip_writer(const zip_writer &) = delete;
    zip_writer &operator=(const zip_writer &) = delete;

    bool valid() const { return stream_.good(); }

    bool write(const void *data, std::size_t size) {
        stream_.write(static_cast<const char *>(data),
                      static_cast<std::streamsize>(size));

        if (!stream_.good()) {
            return false;
        }

        position_ += size;
        return true;
    }

    std::uint64_t position() const { return position_; }

    bool finish() {
        stream_.close();
        return !stream_.fail();
    }

  private:
    std::ofstream stream_;
    std::uint64_t position_ = 0;
};

class zip_reader {
  public:
    explicit zip_reader(const std::string &path)
        : stream_(file::native_path(path), std::ios::binary) {
        if (!stream_.good()) {
            return;
        }

        stream_.seekg(0, std::ios::end);

        if (!stream_.good()) {
            return;
        }

        const std::streampos end = stream_.tellg();

        if (end < std::streampos(0)) {
            return;
        }

        size_ = static_cast<std::uint64_t>(static_cast<std::streamoff>(end));
        valid_ = true;
    }

    zip_reader(const zip_reader &) = delete;
    zip_reader &operator=(const zip_reader &) = delete;

    bool valid() const { return valid_; }
    std::uint64_t size() const { return size_; }

    bool seek(std::uint64_t position) {
        if (position > size_) {
            return false;
        }

        stream_.clear();
        stream_.seekg(static_cast<std::streamoff>(position), std::ios::beg);

        if (!stream_.good()) {
            return false;
        }

        position_ = position;
        return true;
    }

    bool read(void *data, std::size_t size) {
        if (size > size_ - position_) {
            return false;
        }

        stream_.read(static_cast<char *>(data),
                     static_cast<std::streamsize>(size));

        if (stream_.gcount() != static_cast<std::streamsize>(size)) {
            return false;
        }

        position_ += size;
        return true;
    }

  private:
    std::ifstream stream_;
    std::uint64_t size_ = 0;
    std::uint64_t position_ = 0;
    bool valid_ = false;
};

struct central_record {
    std::uint32_t crc;
    std::uint32_t compressed_size;
    std::uint32_t uncompressed_size;
    std::uint32_t local_offset;
    std::string name;
};

bool compress_entry(zip_writer &writer, const std::uint8_t *data,
                    std::size_t size, std::uint32_t &crc,
                    std::uint64_t &compressed_size) {
    z_stream stream{};

    if (deflateInit2(&stream, Z_DEFAULT_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8,
                     Z_DEFAULT_STRATEGY) != Z_OK) {
        return false;
    }

    std::vector<std::uint8_t> output(chunk_size);
    crc = crc32(0L, Z_NULL, 0);
    compressed_size = 0;
    bool ok = true;

    const auto emit = [&](std::size_t produced) {
        if (produced == 0) {
            return true;
        }

        if (compressed_size + produced > max_u32) {
            compressed_size = static_cast<std::uint64_t>(max_u32) + 1;
            return false;
        }

        if (!writer.write(output.data(), produced)) {
            return false;
        }

        compressed_size += produced;
        return true;
    };

    std::size_t offset = 0;

    while (ok && offset < size) {
        const std::size_t take =
            std::min<std::size_t>(size - offset, chunk_size);

        stream.next_in = reinterpret_cast<Bytef *>(
            const_cast<std::uint8_t *>(data + offset));

        stream.avail_in = static_cast<uInt>(take);
        crc = crc32(crc, stream.next_in, static_cast<uInt>(take));
        offset += take;

        do {
            stream.next_out = output.data();
            stream.avail_out = static_cast<uInt>(output.size());
            const int status = deflate(&stream, Z_NO_FLUSH);

            if (status != Z_OK && status != Z_BUF_ERROR) {
                ok = false;
                break;
            }

            if (!emit(output.size() - stream.avail_out)) {
                ok = false;
                break;
            }

            if (status == Z_BUF_ERROR) {
                break;
            }
        } while (stream.avail_in > 0 || stream.avail_out == 0);
    }

    while (ok) {
        stream.next_out = output.data();
        stream.avail_out = static_cast<uInt>(output.size());
        const int status = deflate(&stream, Z_FINISH);

        if (status != Z_OK && status != Z_STREAM_END) {
            ok = false;
            break;
        }

        if (!emit(output.size() - stream.avail_out)) {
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

bool inflate_entry(zip_reader &reader, std::uint16_t method,
                   std::uint32_t compressed_size,
                   std::uint32_t uncompressed_size,
                   std::vector<std::uint8_t> &bytes, std::uint32_t &crc) {
    bytes.clear();

    bytes.reserve(static_cast<std::size_t>(
        std::min<std::uint64_t>(uncompressed_size, chunk_size)));

    crc = crc32(0L, Z_NULL, 0);

    if (method == method_stored) {
        if (compressed_size != uncompressed_size) {
            return false;
        }

        std::vector<std::uint8_t> buffer(chunk_size);
        std::uint32_t remaining = compressed_size;

        while (remaining > 0) {
            const std::size_t take = static_cast<std::size_t>(
                std::min<std::uint32_t>(remaining, chunk_size));

            if (!reader.read(buffer.data(), take)) {
                return false;
            }

            bytes.insert(bytes.end(), buffer.begin(), buffer.begin() + take);
            remaining -= static_cast<std::uint32_t>(take);
        }

        crc = crc32(crc, bytes.data(), static_cast<uInt>(bytes.size()));
        return true;
    }

    z_stream stream{};

    if (inflateInit2(&stream, -MAX_WBITS) != Z_OK) {
        return false;
    }

    std::vector<std::uint8_t> input(chunk_size);
    std::vector<std::uint8_t> output(chunk_size);
    std::uint32_t remaining = compressed_size;
    bool ok = true;
    bool finished = false;

    while (ok && remaining > 0 && !finished) {
        const std::size_t take = static_cast<std::size_t>(
            std::min<std::uint32_t>(remaining, chunk_size));

        if (!reader.read(input.data(), take)) {
            ok = false;
            break;
        }

        remaining -= static_cast<std::uint32_t>(take);
        stream.next_in = input.data();
        stream.avail_in = static_cast<uInt>(take);

        while (ok) {
            stream.next_out = output.data();
            stream.avail_out = static_cast<uInt>(output.size());
            const int status = inflate(&stream, Z_NO_FLUSH);

            if (status != Z_OK && status != Z_STREAM_END &&
                status != Z_BUF_ERROR) {
                ok = false;
                break;
            }

            const std::size_t produced = output.size() - stream.avail_out;

            if (bytes.size() + produced > uncompressed_size) {
                ok = false;
                break;
            }

            crc = crc32(crc, output.data(), static_cast<uInt>(produced));

            bytes.insert(bytes.end(), output.begin(),
                         output.begin() + produced);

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

bool find_eocd(zip_reader &reader, std::uint64_t &eocd_offset) {
    const std::uint64_t size = reader.size();

    if (size < eocd_length) {
        return false;
    }

    const std::uint64_t window =
        std::min<std::uint64_t>(size, eocd_search_window);

    const std::uint64_t start = size - window;
    std::vector<std::uint8_t> tail(static_cast<std::size_t>(window));

    if (!reader.seek(start) || !reader.read(tail.data(), tail.size())) {
        return false;
    }

    for (std::size_t index = tail.size(); index >= eocd_length; --index) {
        const std::size_t candidate = index - eocd_length;

        if (load_u32(tail.data() + candidate) != eocd_signature) {
            continue;
        }

        const std::uint16_t comment_length =
            load_u16(tail.data() + candidate + 20);

        if (start + candidate + eocd_length + comment_length == size) {
            eocd_offset = start + candidate;
            return true;
        }
    }

    return false;
}

bool write_local_header(zip_writer &writer, const entry &item) {
    std::vector<std::uint8_t> header;
    header.reserve(local_header_length + item.name.size());

    append_u32(header, local_header_signature);
    append_u16(header, 20);
    append_u16(header, flag_utf8 | flag_data_descriptor);
    append_u16(header, method_deflated);
    append_u16(header, 0);
    append_u16(header, 0x0021);
    append_u32(header, 0);
    append_u32(header, 0);
    append_u32(header, 0);
    append_u16(header, static_cast<std::uint16_t>(item.name.size()));
    append_u16(header, 0);
    header.insert(header.end(), item.name.begin(), item.name.end());
    return writer.write(header.data(), header.size());
}

bool write_central_header(zip_writer &writer, const central_record &record) {
    std::vector<std::uint8_t> header;
    header.reserve(central_header_length + record.name.size());

    append_u32(header, central_header_signature);
    append_u16(header, 20);
    append_u16(header, 20);
    append_u16(header, flag_utf8 | flag_data_descriptor);
    append_u16(header, method_deflated);
    append_u16(header, 0);
    append_u16(header, 0x0021);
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
    header.insert(header.end(), record.name.begin(), record.name.end());
    return writer.write(header.data(), header.size());
}

} // namespace

bool safe_relative(const std::string &value) {
    if (value.empty() || value.front() == '/' || value.front() == '\\') {
        return false;
    }

    std::size_t start = 0;

    while (start <= value.size()) {
        const std::size_t slash = value.find_first_of("/\\", start);

        const std::size_t end =
            slash == std::string::npos ? value.size() : slash;

        const std::string_view part(value.data() + start, end - start);

        if (part.empty() || part == "." || part == ".." ||
            part.find(':') != std::string_view::npos) {
            return false;
        }

        if (slash == std::string::npos) {
            break;
        }

        start = slash + 1;
    }

    return true;
}

bool write(const std::string &path, const std::vector<entry> &entries) {
    zip_writer writer(path);

    if (!writer.valid()) {
        file::record_failure(file::file_operation::Write, path,
                             "cannot create archive for writing");

        return false;
    }

    std::vector<central_record> records;
    records.reserve(entries.size());
    std::string failure;

    for (const entry &item : entries) {
        if (item.name.empty() || item.name.size() > max_u16) {
            failure = "invalid archive entry name: " + item.name;
            break;
        }

        if (item.bytes.size() > max_u32) {
            failure = "entry exceeds 4 GiB, ZIP64 is unsupported: " + item.name;
            break;
        }

        const std::uint64_t local_offset = writer.position();

        if (local_offset > max_u32) {
            failure = "archive exceeds 4 GiB, ZIP64 is unsupported";
            break;
        }

        if (!write_local_header(writer, item)) {
            failure = "write local header: " + item.name;
            break;
        }

        std::uint32_t crc = 0;
        std::uint64_t compressed_size = 0;

        if (!compress_entry(writer, item.bytes.data(), item.bytes.size(), crc,
                            compressed_size)) {
            failure =
                compressed_size > max_u32
                    ? "compressed entry exceeds 4 GiB, ZIP64 is unsupported: " +
                          item.name
                    : "compress entry: " + item.name;

            break;
        }

        std::vector<std::uint8_t> descriptor;
        descriptor.reserve(16);
        append_u32(descriptor, descriptor_signature);
        append_u32(descriptor, crc);
        append_u32(descriptor, static_cast<std::uint32_t>(compressed_size));
        append_u32(descriptor, static_cast<std::uint32_t>(item.bytes.size()));

        if (!writer.write(descriptor.data(), descriptor.size())) {
            failure = "write data descriptor: " + item.name;
            break;
        }

        records.push_back({crc, static_cast<std::uint32_t>(compressed_size),
                           static_cast<std::uint32_t>(item.bytes.size()),
                           static_cast<std::uint32_t>(local_offset),
                           item.name});
    }

    if (failure.empty()) {
        const std::uint64_t central_offset = writer.position();

        if (central_offset > max_u32) {
            failure = "archive exceeds 4 GiB, ZIP64 is unsupported";
        } else if (records.size() > max_u16) {
            failure = "too many archive entries, ZIP64 is unsupported";
        }

        if (failure.empty()) {
            for (const central_record &record : records) {
                if (!write_central_header(writer, record)) {
                    failure = "write central directory: " + record.name;
                    break;
                }
            }
        }

        if (failure.empty()) {
            const std::uint64_t central_size =
                writer.position() - central_offset;

            if (central_size > max_u32) {
                failure =
                    "central directory exceeds 4 GiB, ZIP64 is unsupported";
            } else {
                std::vector<std::uint8_t> eocd;
                eocd.reserve(eocd_length);
                append_u32(eocd, eocd_signature);
                append_u16(eocd, 0);
                append_u16(eocd, 0);
                append_u16(eocd, static_cast<std::uint16_t>(records.size()));
                append_u16(eocd, static_cast<std::uint16_t>(records.size()));
                append_u32(eocd, static_cast<std::uint32_t>(central_size));
                append_u32(eocd, static_cast<std::uint32_t>(central_offset));
                append_u16(eocd, 0);

                if (!writer.write(eocd.data(), eocd.size())) {
                    failure = "write end of central directory";
                }
            }
        }
    }

    if (!writer.finish() && failure.empty()) {
        failure = "close archive";
    }

    if (!failure.empty()) {
        file::record_failure(file::file_operation::Write, path, failure);
        return false;
    }

    return true;
}

bool read(const std::string &path, std::vector<entry> &entries) {
    zip_reader reader(path);

    if (!reader.valid()) {
        return false;
    }

    std::uint64_t eocd_offset = 0;

    if (!find_eocd(reader, eocd_offset)) {
        return false;
    }

    std::uint8_t eocd[eocd_length] = {};

    if (!reader.seek(eocd_offset) || !reader.read(eocd, eocd_length)) {
        return false;
    }

    const std::uint16_t disk = load_u16(eocd + 4);
    const std::uint16_t central_disk = load_u16(eocd + 6);
    const std::uint16_t entries_on_disk = load_u16(eocd + 8);
    const std::uint16_t entries_total = load_u16(eocd + 10);
    const std::uint32_t central_size = load_u32(eocd + 12);
    const std::uint32_t central_offset = load_u32(eocd + 16);

    if (disk != 0 || central_disk != 0 || entries_on_disk != entries_total) {
        return false;
    }

    const std::uint64_t central_end =
        static_cast<std::uint64_t>(central_offset) + central_size;

    if (central_end > eocd_offset) {
        return false;
    }

    std::uint64_t cursor = central_offset;

    for (std::uint16_t index = 0; index < entries_total; ++index) {
        std::uint8_t central[central_header_length] = {};

        if (cursor + central_header_length > central_end ||
            !reader.seek(cursor) ||
            !reader.read(central, central_header_length)) {
            return false;
        }

        if (load_u32(central) != central_header_signature) {
            return false;
        }

        const std::uint16_t flags = load_u16(central + 8);
        const std::uint16_t method = load_u16(central + 10);
        const std::uint32_t expected_crc = load_u32(central + 16);
        const std::uint32_t compressed_size = load_u32(central + 20);
        const std::uint32_t uncompressed_size = load_u32(central + 24);
        const std::uint16_t name_length = load_u16(central + 28);
        const std::uint16_t extra_length = load_u16(central + 30);
        const std::uint16_t comment_length = load_u16(central + 32);
        const std::uint32_t local_offset = load_u32(central + 42);

        if ((flags & flag_encrypted) != 0 ||
            (method != method_stored && method != method_deflated) ||
            name_length == 0) {
            return false;
        }

        const std::uint64_t header_end = cursor + central_header_length +
                                         name_length + extra_length +
                                         comment_length;

        if (header_end > central_end) {
            return false;
        }

        std::vector<std::uint8_t> name_bytes(name_length);

        if (!reader.read(name_bytes.data(), name_length)) {
            return false;
        }

        const std::string name(
            reinterpret_cast<const char *>(name_bytes.data()), name_length);

        if (!valid_utf8(name) || name.find('\0') != std::string::npos) {
            return false;
        }

        std::uint8_t local[local_header_length] = {};

        if (static_cast<std::uint64_t>(local_offset) + local_header_length >
                reader.size() ||
            !reader.seek(local_offset) ||
            !reader.read(local, local_header_length)) {
            return false;
        }

        if (load_u32(local) != local_header_signature) {
            return false;
        }

        const std::uint16_t local_flags = load_u16(local + 6);
        const std::uint16_t local_method = load_u16(local + 8);
        const std::uint16_t local_name_length = load_u16(local + 26);
        const std::uint16_t local_extra_length = load_u16(local + 28);

        if ((local_flags & flag_encrypted) != 0 || local_method != method ||
            local_name_length != name_length) {
            return false;
        }

        const std::uint64_t data_offset =
            static_cast<std::uint64_t>(local_offset) + local_header_length +
            local_name_length + local_extra_length;

        if (data_offset + compressed_size > reader.size()) {
            return false;
        }

        std::vector<std::uint8_t> local_name(local_name_length);

        if (!reader.read(local_name.data(), local_name_length) ||
            !std::equal(local_name.begin(), local_name.end(),
                        name_bytes.begin())) {
            return false;
        }

        if (!reader.seek(data_offset)) {
            return false;
        }

        std::vector<std::uint8_t> bytes;
        std::uint32_t actual_crc = 0;

        if (!inflate_entry(reader, method, compressed_size, uncompressed_size,
                           bytes, actual_crc) ||
            actual_crc != expected_crc || bytes.size() != uncompressed_size) {
            return false;
        }

        entries.push_back({name, std::move(bytes)});
        cursor = header_end;
    }

    return true;
}

} // namespace mano::engine::platform::archive
