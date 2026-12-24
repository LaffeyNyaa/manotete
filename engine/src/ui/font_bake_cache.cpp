#include "manotete/engine/ui/font_bake_cache.h"

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include <ft2build.h>
#include <zlib.h>
#include FT_FREETYPE_H

#include "manotete/engine/core/bytes.h"
#include "manotete/engine/core/hash.h"

namespace manotete::engine::ui {
namespace {
/// Tagged into every fingerprint so a future layout change in the file, the
/// metrics it stores or the bake rules retires old files by naming them
/// differently instead of needing a migration.
constexpr std::string_view bake_format_tag = "manotetefontbake1";

constexpr std::uint32_t bake_file_magic = 0x314B4642U;
constexpr std::uint32_t bake_file_format = 1U;
constexpr std::uint64_t bake_max_raw_bytes = 64ULL * 1024ULL * 1024ULL;
constexpr std::uint32_t bake_max_entries = 200000U;
constexpr std::uint32_t bake_max_texel_side = 1024U;

/// A bounds-checked little-endian cursor; every read fails closed so a
/// truncated file is reported as corrupt instead of reading past its end.
struct bake_reader {
    core::const_byte_span bytes;
    std::size_t at = 0;

    bool take(std::size_t size, core::const_byte_span &out) {
        if (bytes.size() - at < size) {
            return false;
        }

        out = bytes.subspan(at, size);
        at += size;

        return true;
    }

    bool u8(std::uint32_t &out) {
        core::const_byte_span part;

        if (!take(1U, part)) {
            return false;
        }

        out = static_cast<std::uint32_t>(part.front());
        return true;
    }

    bool u16(std::uint32_t &out) {
        core::const_byte_span part;

        if (!take(2U, part)) {
            return false;
        }

        out =
            static_cast<std::uint32_t>(
                static_cast<std::uint8_t>(part.front())) |
            (static_cast<std::uint32_t>(static_cast<std::uint8_t>(part.back()))
             << 8U);

        return true;
    }

    bool u32(std::uint32_t &out) {
        std::uint32_t low = 0;
        std::uint32_t high = 0;

        if (!u16(low) || !u16(high)) {
            return false;
        }

        out = low | (high << 16U);
        return true;
    }

    bool u64(std::uint64_t &out) {
        std::uint32_t low = 0;
        std::uint32_t high = 0;

        if (!u32(low) || !u32(high)) {
            return false;
        }

        out = static_cast<std::uint64_t>(low) |
              (static_cast<std::uint64_t>(high) << 32U);

        return true;
    }

    bool f32(float &out) {
        std::uint32_t bits = 0;

        if (!u32(bits)) {
            return false;
        }

        out = std::bit_cast<float>(bits);
        return true;
    }
};

struct bake_encode_helpers {
    static void append_u8(std::vector<std::uint8_t> &out, std::uint32_t value) {
        out.push_back(static_cast<std::uint8_t>(value & 0xFFU));
    }

    static void append_u16(std::vector<std::uint8_t> &out,
                           std::uint32_t value) {
        bake_encode_helpers::append_u8(out, value);
        append_u8(out, value >> 8U);
    }

    static void append_u32(std::vector<std::uint8_t> &out,
                           std::uint64_t value) {
        bake_encode_helpers::append_u16(out, static_cast<std::uint32_t>(value));
        append_u16(out, static_cast<std::uint32_t>(value >> 16U));
    }

    static void append_u64(std::vector<std::uint8_t> &out,
                           std::uint64_t value) {
        append_u32(out, value);
        append_u32(out, value >> 32U);
    }

    static void append_f32(std::vector<std::uint8_t> &out, float value) {
        bake_encode_helpers::append_u32(out,
                                        std::bit_cast<std::uint32_t>(value));
    }

    static std::uint64_t mix_bytes(std::uint64_t value,
                                   core::const_byte_span bytes) {
        return core::fnv1a_bytes(bytes.data(), bytes.size(),
                                 core::fnv_seed{.value = value});
    }

    static std::uint64_t mix_number(std::uint64_t value, std::int64_t number) {
        return bake_encode_helpers::mix_bytes(
            value, std::as_bytes(std::span<const std::int64_t>{&number, 1}));
    }

    static std::uint64_t
    mix_blob(std::uint64_t value,
             const std::shared_ptr<const font_blob> &blob) {
        if (blob == nullptr) {
            return bake_encode_helpers::mix_number(value, -1);
        }

        value = bake_encode_helpers::mix_number(
            value, static_cast<std::int64_t>(blob->bytes.size()));

        return bake_encode_helpers::mix_bytes(
            value, std::as_bytes(std::span{blob->bytes}));
    }
};
} // namespace

std::uint64_t font_bake_fingerprint(const font_set &fonts,
                                    std::string_view game_version) {
    std::uint64_t value = core::fnv1a(bake_format_tag);

    value = core::fnv1a(game_version, value);
    value = bake_encode_helpers::mix_number(value, FREETYPE_MAJOR);
    value = bake_encode_helpers::mix_number(value, FREETYPE_MINOR);
    value = bake_encode_helpers::mix_number(value, FREETYPE_PATCH);
    value = bake_encode_helpers::mix_number(value, bake_pixels_per_em);
    value = bake_encode_helpers::mix_number(value, spread_texels);
    value = bake_encode_helpers::mix_blob(value, fonts.body);
    value = bake_encode_helpers::mix_blob(value, fonts.title);
    value = bake_encode_helpers::mix_blob(value, fonts.fallback);

    return value;
}

std::vector<std::uint8_t> font_bake_encode(
    std::uint64_t fingerprint,
    const std::unordered_map<std::uint64_t, baked_glyph> &entries) {
    std::vector<std::uint64_t> keys;
    keys.reserve(entries.size());

    for (const auto &[key, glyph] : entries) {
        keys.push_back(key);
    }

    std::ranges::sort(keys);

    if (keys.empty() || keys.size() > bake_max_entries) {
        return {};
    }

    std::vector<std::uint8_t> raw;

    for (const std::uint64_t key : keys) {
        const baked_glyph &glyph = entries.at(key);
        const bool shows = glyph.visible;

        bake_encode_helpers::append_u64(raw, key);
        bake_encode_helpers::append_u8(raw, shows ? 1U : 0U);

        bake_encode_helpers::append_u16(
            raw, shows ? static_cast<std::uint32_t>(glyph.texel_width) : 0U);

        bake_encode_helpers::append_u16(
            raw, shows ? static_cast<std::uint32_t>(glyph.texel_height) : 0U);

        bake_encode_helpers::append_f32(raw, glyph.advance);
        bake_encode_helpers::append_f32(raw, glyph.width);
        bake_encode_helpers::append_f32(raw, glyph.height);
        bake_encode_helpers::append_f32(raw, glyph.bearing_x);
        bake_encode_helpers::append_f32(raw, glyph.bearing_y);

        if (shows) {
            raw.insert(raw.end(), glyph.texels.begin(), glyph.texels.end());

            if (raw.size() > bake_max_raw_bytes) {
                return {};
            }
        }
    }

    const uLongf room = compressBound(static_cast<uLong>(raw.size()));
    std::vector<std::uint8_t> out;

    bake_encode_helpers::append_u32(out, bake_file_magic);
    bake_encode_helpers::append_u32(out, bake_file_format);
    bake_encode_helpers::append_u64(out, fingerprint);

    bake_encode_helpers::append_u32(out,
                                    static_cast<std::uint32_t>(keys.size()));

    bake_encode_helpers::append_u32(out,
                                    static_cast<std::uint32_t>(raw.size()));

    const std::size_t body = out.size();

    out.resize(body + static_cast<std::size_t>(room));

    uLongf produced = room;

    const std::span<std::uint8_t> tail = std::span{out}.subspan(body);

    if (compress2(tail.data(), &produced, raw.data(),
                  static_cast<uLong>(raw.size()),
                  Z_DEFAULT_COMPRESSION) != Z_OK) {
        return {};
    }

    out.resize(body + static_cast<std::size_t>(produced));

    return out;
}

namespace {
/// The promise a bake file header carries: how many rows the body holds, how
/// large the body inflates to, and the compressed bytes themselves.
struct bake_header {
    std::uint32_t count = 0;
    std::uint32_t raw_size = 0;
    core::const_byte_span payload;
};

struct bake_decode_helpers {
    static bool read_bake_header(std::uint64_t fingerprint,
                                 core::const_byte_span bytes,
                                 bake_header &out) {
        bake_reader header{.bytes = bytes};

        std::uint32_t magic = 0;
        std::uint32_t format = 0;
        std::uint64_t stored = 0;

        if (!header.u32(magic) || magic != bake_file_magic) {
            return false;
        }

        if (!header.u32(format) || format != bake_file_format) {
            return false;
        }

        if (!header.u64(stored) || stored != fingerprint) {
            return false;
        }

        if (!header.u32(out.count) || out.count == 0U ||
            out.count > bake_max_entries) {
            return false;
        }

        if (!header.u32(out.raw_size) || out.raw_size == 0U ||
            out.raw_size > bake_max_raw_bytes) {
            return false;
        }

        return header.take(header.bytes.size() - header.at, out.payload) &&
               !out.payload.empty();
    }

    static bool inflate_bake_body(const bake_header &header,
                                  std::vector<std::uint8_t> &out) {
        out.resize(header.raw_size);
        uLongf produced = header.raw_size;

        return uncompress(
                   out.data(), &produced,
                   std::bit_cast<const Bytef *>(
                       std::bit_cast<std::uintptr_t>(header.payload.data())),
                   static_cast<uLong>(header.payload.size())) == Z_OK &&
               produced == header.raw_size;
    }

    /// One decoded row: its map key and the glyph that key stands for. Bundled
    /// so the two outputs of the row reader cannot be swapped at a call.
    struct bake_row {
        std::uint64_t key = 0;
        baked_glyph glyph;
    };

    /// Reads one row and its guard rails: keys strictly ascend, the face and
    /// code point stay inside what the encoder can produce, and a glyph only
    /// claims texels when it is visible.
    /// @throws std::bad_alloc when a container or string grows.
    static bool decode_bake_row(bake_reader &rows, std::uint32_t index,
                                std::uint64_t previous, bake_row &out) {
        std::uint32_t visible = 0;
        std::uint32_t width = 0;
        std::uint32_t height = 0;

        if (!rows.u64(out.key) || !rows.u8(visible) || !rows.u16(width) ||
            !rows.u16(height) || !rows.f32(out.glyph.advance) ||
            !rows.f32(out.glyph.width) || !rows.f32(out.glyph.height) ||
            !rows.f32(out.glyph.bearing_x) || !rows.f32(out.glyph.bearing_y)) {
            return false;
        }

        const std::uint64_t face = out.key >> 32U;
        const auto codepoint = static_cast<std::uint32_t>(out.key);

        if ((index > 0U && out.key <= previous) || face > 1U ||
            codepoint >= 0x110000U ||
            (codepoint >= 0xD800U && codepoint < 0xE000U) || visible > 1U) {
            return false;
        }

        const bool shows = visible == 1U;

        if (shows != (width != 0U) || shows != (height != 0U) ||
            (shows &&
             (width > bake_max_texel_side || height > bake_max_texel_side))) {
            return false;
        }

        out.glyph.face = static_cast<font_face>(face);
        out.glyph.codepoint = codepoint;
        out.glyph.visible = shows;
        out.glyph.texel_width = static_cast<int>(width);
        out.glyph.texel_height = static_cast<int>(height);

        if (!shows) {
            return true;
        }

        core::const_byte_span texels;

        if (!rows.take(static_cast<std::size_t>(width) *
                           static_cast<std::size_t>(height),
                       texels)) {
            return false;
        }

        out.glyph.texels.resize(texels.size());

        std::ranges::transform(
            texels, out.glyph.texels.begin(),
            [](std::byte value) { return static_cast<std::uint8_t>(value); });

        return true;
    }
};
} // namespace

std::optional<std::unordered_map<std::uint64_t, baked_glyph>>
font_bake_decode(std::uint64_t fingerprint, core::const_byte_span bytes) {
    bake_header header;

    if (!bake_decode_helpers::read_bake_header(fingerprint, bytes, header)) {
        return std::nullopt;
    }

    std::vector<std::uint8_t> raw;

    if (!bake_decode_helpers::inflate_bake_body(header, raw)) {
        return std::nullopt;
    }

    bake_reader rows{.bytes = std::as_bytes(std::span{raw})};
    std::unordered_map<std::uint64_t, baked_glyph> entries;

    entries.reserve(header.count);

    std::uint64_t previous = 0;

    for (std::uint32_t index = 0; index < header.count; ++index) {
        bake_decode_helpers::bake_row row;

        if (!bake_decode_helpers::decode_bake_row(rows, index, previous, row)) {
            return std::nullopt;
        }

        entries.emplace(row.key, std::move(row.glyph));
        previous = row.key;
    }

    if (rows.at != rows.bytes.size()) {
        return std::nullopt;
    }

    return entries;
}
} // namespace manotete::engine::ui
