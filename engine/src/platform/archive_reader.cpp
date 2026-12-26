#include <cstddef>
#include <cstdint>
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
#include "manotete/engine/platform/raw_zlib.h"
#include "manotete/engine/platform/zip_container_reader.h"
#include "manotete/engine/platform/zip_reader.h"

namespace manotete::engine::platform::archive::detail {
namespace {
/// Rejects malformed names before they reach the game's path handling; a real
/// U+FFFD is three bytes and decodes to the same code point, so only the
/// one-byte replacement marks a broken sequence.
bool valid_utf8(std::string_view value) {
    std::size_t offset = 0;

    while (offset < value.size()) {
        const core::utf8_codepoint decoded = core::utf8_decode(value, offset);

        if (decoded.code == U'\uFFFD' && decoded.length == 1) {
            return false;
        }

        offset += decoded.length;
    }

    return true;
}
} // namespace

bool zip_reader::read_zip(const std::string &path,
                          std::vector<entry> &entries) {
    zip_reader source(path);

    if (!source.valid()) {
        return false;
    }

    zip_container_reader container(source);

    if (!container.valid()) {
        return false;
    }

    const std::uint32_t total = container.count();

    if (total > max_entries) {
        return false;
    }

    entries.reserve(entries.size() + total);

    std::uint64_t total_uncompressed = 0;

    for (std::uint32_t index = 0; index < total; ++index) {
        zip_container_reader::entry_record record;

        if (!container.stat(index, record)) {
            return false;
        }

        if ((record.bit_flag & flag_encrypted) != 0 || record.encrypted ||
            (record.method != method_stored &&
             record.method != method_deflated)) {
            return false;
        }

        if (record.uncompressed_size >= max_zip32 ||
            record.compressed_size >= max_zip32 ||
            record.local_header_offset >= max_zip32) {
            return false;
        }

        total_uncompressed += record.uncompressed_size;

        if (total_uncompressed > max_uncompressed_bytes) {
            return false;
        }

        std::string name;

        if (!container.name(index, name)) {
            return false;
        }

        if (name.find('\0') != std::string::npos || !valid_utf8(name) ||
            !container.local_header_matches(record, name)) {
            return false;
        }

        entry built;

        if (!container.extract(
                {.index = index, .expected_size = record.uncompressed_size},
                built.bytes)) {
            return false;
        }

        built.name = std::move(name);
        entries.push_back(std::move(built));
    }

    return true;
}
} // namespace manotete::engine::platform::archive::detail

namespace manotete::engine::platform::archive {
bool archive_io::raw_inflate(core::const_byte_span source,
                             std::size_t expected_size,
                             std::vector<std::uint8_t> &out) {
    out.clear();

    if (source.empty()) {
        return expected_size == 0;
    }

    out.reserve(expected_size);
    detail::raw_zlib pump;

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

        const std::span<const std::uint8_t> window = pump.produced(produced);

        out.insert(out.end(), window.begin(), window.end());

        finished = status == Z_STREAM_END;

        if (!finished && pump.wants_more_input()) {
            return false;
        }
    }

    return out.size() == expected_size;
}

bool archive_io::raw_deflate(core::const_byte_span source,
                             std::vector<std::uint8_t> &out) {
    out.clear();
    detail::raw_zlib pump;

    if (!pump.start_deflate(source)) {
        return false;
    }

    for (;;) {
        std::size_t produced = 0;
        const int status = pump.step(Z_FINISH, produced);

        if (status != Z_OK && status != Z_BUF_ERROR && status != Z_STREAM_END) {
            return false;
        }

        const std::span<const std::uint8_t> window = pump.produced(produced);

        out.insert(out.end(), window.begin(), window.end());

        if (status == Z_STREAM_END) {
            return true;
        }
    }
}
} // namespace manotete::engine::platform::archive
