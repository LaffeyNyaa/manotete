#include <algorithm>
#include <bit>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <iterator>
#include <memory>
#include <optional>
#include <ranges>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include <ft2build.h>
#include <zlib.h>
#include FT_FREETYPE_H

#include "manotete/engine/core/hash.h"
#include "manotete/engine/core/utf8.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/paths.h"
#include "manotete/engine/ui/font_bake_cache.h"
#include "manotete/engine/ui/glyph_key.h"
#include "manotete/engine/ui/text_engine_state.h"

namespace manotete::engine::ui {
namespace {
/** Tagged into every fingerprint so a future layout change in the file, the
    metrics it stores or the bake rules retires old files by naming them
    differently instead of needing a migration. */
constexpr std::string_view bake_format_tag = "manotetefontbake1";

constexpr std::uint32_t bake_file_magic = 0x314B4642U;
constexpr std::uint32_t bake_file_format = 1U;
constexpr std::uint64_t bake_max_file_bytes = 32ULL * 1024ULL * 1024ULL;
constexpr std::uint64_t bake_max_raw_bytes = 64ULL * 1024ULL * 1024ULL;
constexpr std::uint32_t bake_max_entries = 200000U;
constexpr std::uint32_t bake_max_texel_side = 1024U;

/** A previous fingerprint's files kept after a prune, so a quick rollback of
    the game or its fonts hits the cache again instead of rebaking. */
constexpr std::size_t bake_keep_previous = 2;

void append_u8(std::vector<std::uint8_t> &out, std::uint32_t value) {
    out.push_back(static_cast<std::uint8_t>(value & 0xFFU));
}

void append_u16(std::vector<std::uint8_t> &out, std::uint32_t value) {
    append_u8(out, value);
    append_u8(out, value >> 8U);
}

void append_u32(std::vector<std::uint8_t> &out, std::uint64_t value) {
    append_u16(out, static_cast<std::uint32_t>(value));
    append_u16(out, static_cast<std::uint32_t>(value >> 16U));
}

void append_u64(std::vector<std::uint8_t> &out, std::uint64_t value) {
    append_u32(out, value);
    append_u32(out, value >> 32U);
}

void append_f32(std::vector<std::uint8_t> &out, float value) {
    append_u32(out, std::bit_cast<std::uint32_t>(value));
}

/** A bounds-checked little-endian cursor; every read fails closed so a
    truncated file is reported as corrupt instead of reading past its end. */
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

std::uint64_t mix_bytes(std::uint64_t value, core::const_byte_span bytes) {
    return core::fnv1a_bytes(bytes.data(), bytes.size(),
                             core::fnv_seed{.value = value});
}

std::uint64_t mix_number(std::uint64_t value, std::int64_t number) {
    return mix_bytes(value,
                     std::as_bytes(std::span<const std::int64_t>{&number, 1}));
}

std::uint64_t mix_blob(std::uint64_t value,
                       const std::shared_ptr<const font_blob> &blob) {
    if (blob == nullptr) {
        return mix_number(value, -1);
    }

    value = mix_number(value, static_cast<std::int64_t>(blob->bytes.size()));

    return mix_bytes(value, std::as_bytes(std::span{blob->bytes}));
}
} // namespace

std::uint64_t font_bake_fingerprint(const font_set &fonts,
                                    std::string_view game_version) {
    std::uint64_t value = core::fnv1a(bake_format_tag);

    value = core::fnv1a(game_version, value);
    value = mix_number(value, FREETYPE_MAJOR);
    value = mix_number(value, FREETYPE_MINOR);
    value = mix_number(value, FREETYPE_PATCH);
    value = mix_number(value, bake_pixels_per_em);
    value = mix_number(value, spread_texels);
    value = mix_blob(value, fonts.body);
    value = mix_blob(value, fonts.title);
    value = mix_blob(value, fonts.fallback);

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

        append_u64(raw, key);
        append_u8(raw, shows ? 1U : 0U);

        append_u16(raw,
                   shows ? static_cast<std::uint32_t>(glyph.texel_width) : 0U);

        append_u16(raw,
                   shows ? static_cast<std::uint32_t>(glyph.texel_height) : 0U);

        append_f32(raw, glyph.advance);
        append_f32(raw, glyph.width);
        append_f32(raw, glyph.height);
        append_f32(raw, glyph.bearing_x);
        append_f32(raw, glyph.bearing_y);

        if (shows) {
            raw.insert(raw.end(), glyph.texels.begin(), glyph.texels.end());

            if (raw.size() > bake_max_raw_bytes) {
                return {};
            }
        }
    }

    const uLongf room = compressBound(static_cast<uLong>(raw.size()));
    std::vector<std::uint8_t> out;

    append_u32(out, bake_file_magic);
    append_u32(out, bake_file_format);
    append_u64(out, fingerprint);
    append_u32(out, static_cast<std::uint32_t>(keys.size()));
    append_u32(out, static_cast<std::uint32_t>(raw.size()));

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
/** The promise a bake file header carries: how many rows the body holds, how
    large the body inflates to, and the compressed bytes themselves. */
struct bake_header {
    std::uint32_t count = 0;
    std::uint32_t raw_size = 0;
    core::const_byte_span payload;
};

bool read_bake_header(std::uint64_t fingerprint, core::const_byte_span bytes,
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

bool inflate_bake_body(const bake_header &header,
                       std::vector<std::uint8_t> &out) {
    out.resize(header.raw_size);
    uLongf produced = header.raw_size;

    return uncompress(out.data(), &produced,
                      std::bit_cast<const Bytef *>(
                          std::bit_cast<std::uintptr_t>(header.payload.data())),
                      static_cast<uLong>(header.payload.size())) == Z_OK &&
           produced == header.raw_size;
}

/** One decoded row: its map key and the glyph that key stands for. Bundled so
    the two outputs of the row reader cannot be swapped at a call. */
struct bake_row {
    std::uint64_t key = 0;
    baked_glyph glyph;
};

/** Reads one row and its guard rails: keys strictly ascend, the face and code
    point stay inside what the encoder can produce, and a glyph only claims
    texels when it is visible. */
bool decode_bake_row(bake_reader &rows, std::uint32_t index,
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
} // namespace

std::optional<std::unordered_map<std::uint64_t, baked_glyph>>
font_bake_decode(std::uint64_t fingerprint, core::const_byte_span bytes) {
    bake_header header;

    if (!read_bake_header(fingerprint, bytes, header)) {
        return std::nullopt;
    }

    std::vector<std::uint8_t> raw;

    if (!inflate_bake_body(header, raw)) {
        return std::nullopt;
    }

    bake_reader rows{.bytes = std::as_bytes(std::span{raw})};
    std::unordered_map<std::uint64_t, baked_glyph> entries;

    entries.reserve(header.count);

    std::uint64_t previous = 0;

    for (std::uint32_t index = 0; index < header.count; ++index) {
        bake_row row;

        if (!decode_bake_row(rows, index, previous, row)) {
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

namespace {
constexpr std::string_view bake_file_pattern = "fontbake-*.bin";

std::string bake_file_name(std::uint64_t fingerprint) {
    return "fontbake-" + std::format("{:016x}", fingerprint) + ".bin";
}

std::string_view bake_file_tail(std::string_view path) {
    const std::size_t slash = path.find_last_of("/\\");
    return slash == std::string_view::npos ? path : path.substr(slash + 1U);
}

/** The entries of this fingerprint's file, or nothing. A file that fails to
    decode is removed here so the completed bake rewrites it cleanly instead of
    a half-written one being retried on every launch. */
std::optional<std::unordered_map<std::uint64_t, baked_glyph>>
read_bake_entries(const std::string &path, std::uint64_t fingerprint) {
    if (path.empty()) {
        return std::nullopt;
    }

    const auto size = platform::file::size(path);

    if (!size.has_value() || *size == 0U || *size > bake_max_file_bytes) {
        if (size.has_value()) {
            platform::file::remove_quiet(path);
        }

        return std::nullopt;
    }

    std::vector<std::uint8_t> bytes;

    try {
        bytes = platform::file::read(path);
    } catch (const std::runtime_error &) {
        return std::nullopt;
    }

    auto decoded = font_bake_decode(
        fingerprint, std::as_bytes(std::span<const std::uint8_t>{bytes}));

    if (!decoded.has_value() || decoded->empty()) {
        platform::file::remove_quiet(path);
        return std::nullopt;
    }

    return decoded;
}

/** Keeps this fingerprint's file plus the most recently touched few, so an
    update loop does not leave a stale file for every version forever. */
void prune_bake_cache(const std::string &directory, const std::string &keep) {
    const std::vector<std::string> names = platform::file::entries(
        directory, bake_file_pattern, platform::file::entry_filter::Files);

    struct stale_file {
        std::string name;
        std::int64_t modified = 0;
    };

    std::vector<stale_file> others;

    for (const std::string &name : names) {
        if (name == bake_file_tail(keep)) {
            continue;
        }

        others.push_back({
            .name = name,
            .modified =
                platform::file::modified(platform::file::join(directory, name))
                    .value_or(0),
        });
    }

    std::ranges::sort(others, std::ranges::greater{}, &stale_file::modified);

    for (std::size_t index = bake_keep_previous; index < others.size();
         ++index) {
        platform::file::remove_quiet(
            platform::file::join(directory, others.at(index).name));
    }
}

/** The four values one bake save carries; heap-allocated so the worker's task
    copy of the job can never throw. */
struct bake_save_job {
    std::unordered_map<std::uint64_t, baked_glyph> entries;
    std::string path;
    std::string directory;
    std::uint64_t fingerprint = 0;
};

void run_bake_save(const bake_save_job &job) noexcept {
    std::string staged;

    try {
        const std::vector<std::uint8_t> bytes =
            font_bake_encode(job.fingerprint, job.entries);

        if (bytes.empty()) {
            return;
        }

        staged = platform::file::temp_path(job.path);

        const std::string_view blob{
            std::bit_cast<const char *>(
                std::bit_cast<std::uintptr_t>(bytes.data())),
            bytes.size()};

        if (platform::file::write_text_quiet(staged, blob) &&
            platform::file::rename(staged, job.path)) {
            prune_bake_cache(job.directory, job.path);
        } else {
            platform::file::remove_quiet(staged);
        }
    } catch (...) {
        if (!staged.empty()) {
            platform::file::remove_quiet(staged);
        }
    }
}

/** Serializes, compresses, stage-writes and prunes on one worker: a startup
    bake file is tens of megabytes raw, far too much to put on the frame the
    menu begins to fade in on. */
void store_font_bake_cache(font_bake_cache &cache) {
    if (cache.directory.empty() || cache.path.empty() ||
        cache.entries.empty()) {
        return;
    }

    auto job = std::make_shared<bake_save_job>();

    job->entries = std::move(cache.entries);
    job->path = cache.path;
    job->directory = cache.directory;
    job->fingerprint = cache.fingerprint;

    cache.saver.start([job]() noexcept { run_bake_save(*job); });
}

/** Reads this fingerprint's cache file, if the platform gave us a user data
    directory at all; losing it only costs the cache, never the launch. */
font_bake_cache make_font_bake_cache(const font_set &fonts) {
    const std::string user = platform::pref_directory();

    const std::uint64_t fingerprint =
        font_bake_fingerprint(fonts, MANOTETE_PROJECT_VERSION);

    std::string directory;
    std::string path;

    if (!user.empty()) {
        directory = platform::file::join(user, "cache/fonts");
        platform::file::make_dir(directory);
        path = platform::file::join(directory, bake_file_name(fingerprint));
    }

    auto entries = read_bake_entries(path, fingerprint);
    const bool hit = entries.has_value();

    return font_bake_cache{
        .entries = hit ? std::move(*entries)
                       : std::unordered_map<std::uint64_t, baked_glyph>{},
        .wanted = {},
        .directory = std::move(directory),
        .path = std::move(path),
        .fingerprint = fingerprint,
        .disk_hit = hit,
        .saver = {},
    };
}
} // namespace
} // namespace manotete::engine::ui

namespace manotete::engine::ui::text_detail {
namespace {
/** Symbols the interface can print besides the localized text itself. */
constexpr std::string_view interface_symbols =
    "×÷±°·—–…‘’“”«»※←→↑↓▲▼◀▶●○■□★☆✓～";

using core::utf8_codepoint;
using core::utf8_decode;

/** Ends the cache's life with the startup set: once every queued glyph has
    reached the atlas the file is written from the worker thread and the texel
    copy held for the save goes away; glyphs the player prints later keep
    baking on demand exactly as before the cache existed. */
void settle_bake_cache(text_engine_state &state) {
    font_bake_cache &cache = state.bake_cache;

    if (cache.finalized || state.prebake_done < state.prebake_total) {
        return;
    }

    cache.finalized = true;

    if (cache.dirty) {
        store_font_bake_cache(cache);
    }

    cache.entries = {};
    cache.wanted = {};
}
} // namespace

text_engine_state make_text_engine_state(gpu::renderer &target) {
    const auto fonts = std::make_shared<font_set>(load_font_set());

    const int workers = std::clamp(
        static_cast<int>(std::thread::hardware_concurrency()) - 1, 1, 4);

    return text_engine_state{
        .rasterizer = text_rasterizer(fonts),
        .atlas = text_atlas(target),
        .prebaker = text_prebaker(workers, fonts),
        .bake_cache = make_font_bake_cache(*fonts),
        .glyphs = {},

        .layouts = {},
        .prebake_codepoints = {},

        .scale = 1.0F,
        .prebake_total = 0,
        .prebake_done = 0,
        .layout_clock = 0,
        .atlas_full = false,
    };
}

text_glyph &store_glyph(text_engine_state &state, const baked_glyph &baked) {
    const std::uint64_t key = glyph_key(baked.face, baked.codepoint);
    auto &glyphs = state.glyphs;
    const auto cached = glyphs.find(key);

    // Every bake of a startup-set glyph keeps its texels, including one an
    // earlier dedup already packed: the save wants the whole set even when the
    // atlas deduplicates the work.
    font_bake_cache &cache = state.bake_cache;

    if (!cache.finalized && cache.wanted.contains(key) &&
        cache.entries.try_emplace(key, baked).second) {
        cache.dirty = true;
    }

    text_glyph *placeholder = nullptr;

    if (cached != glyphs.end()) {
        if (cached->second.visible || !baked.visible) {
            return cached->second;
        }

        placeholder = &cached->second;
    }

    text_glyph glyph;

    glyph.advance = baked.advance;

    if (!baked.visible) {
        if (placeholder != nullptr) {
            return *placeholder;
        }

        return glyphs.emplace(key, glyph).first->second;
    }

    atlas_slot slot;

    if (!state.atlas.reserve(baked.texel_width, baked.texel_height, slot)) {
        // Only a glyph that could fit a fresh page is worth retrying; one that
        // is larger than a page would fail the same way on every rebuild, and
        // must not clear a rebuild another glyph already asked for.
        state.atlas_full =
            state.atlas_full ||
            text_atlas::holds(baked.texel_width, baked.texel_height);

        if (placeholder != nullptr) {
            return *placeholder;
        }

        return glyphs.emplace(key, glyph).first->second;
    }

    state.atlas.upload(slot, baked.texel_width, baked.texel_height,
                       std::span<const std::uint8_t>{baked.texels});

    const auto size = static_cast<float>(text_atlas::page_size);

    glyph.page = slot.page;
    glyph.u0 = static_cast<float>(slot.x) / size;
    glyph.v0 = static_cast<float>(slot.y) / size;
    glyph.u1 = static_cast<float>(slot.x + baked.texel_width) / size;
    glyph.v1 = static_cast<float>(slot.y + baked.texel_height) / size;
    glyph.width = baked.width;
    glyph.height = baked.height;
    glyph.bearing_x = baked.bearing_x;
    glyph.bearing_y = baked.bearing_y;
    glyph.visible = true;

    if (placeholder != nullptr) {
        *placeholder = glyph;
        return *placeholder;
    }

    return glyphs.emplace(key, glyph).first->second;
}

text_glyph &bake_glyph(text_engine_state &state, font_face face,
                       std::uint32_t codepoint) {
    const std::uint64_t key = glyph_key(face, codepoint);
    const auto cached = state.glyphs.find(key);

    if (cached != state.glyphs.end()) {
        return cached->second;
    }

    // The advance comes from metrics alone, so the layout is final at once and
    // only the image is still missing: the glyph appears a frame or two later
    // instead of stalling the frame that first printed it.
    text_glyph placeholder;

    placeholder.advance = state.rasterizer.advance_em(face, codepoint);

    state.prebaker.request(face, codepoint);

    return state.glyphs.emplace(key, placeholder).first->second;
}

text_glyph &bake_glyph_now(text_engine_state &state, font_face face,
                           std::uint32_t codepoint) {
    const std::uint64_t key = glyph_key(face, codepoint);
    const auto cached = state.glyphs.find(key);

    if (cached != state.glyphs.end()) {
        return cached->second;
    }

    baked_glyph baked;

    baked.face = face;
    baked.codepoint = codepoint;
    baked.advance = 0.5F;

    if (!state.rasterizer.bake(face, codepoint, baked)) {
        baked.visible = false;
    }

    return store_glyph(state, baked);
}

float advance_of(text_engine_state &state, font_face face,
                 std::uint32_t codepoint, float size) {
    return bake_glyph(state, face, codepoint).advance * size;
}

float natural_line_height(const text_engine_state &state, font_face face,
                          float size) {
    const float height =
        (state.rasterizer.ascent_em(face) + state.rasterizer.descent_em(face)) *
        size;

    return std::max(height, size * wide_line_ratio);
}

void drain_glyphs(text_engine_state &state, std::uint64_t budget_microseconds) {
    const auto started = std::chrono::steady_clock::now();

    while (true) {
        std::size_t packed = 0;

        while (packed < pack_batch_size) {
            std::optional<baked_glyph> taken = state.prebaker.take();

            if (!taken.has_value()) {
                break;
            }

            store_glyph(state, *taken);

            if (state.prebake_done < state.prebake_total) {
                ++state.prebake_done;
            }

            ++packed;
        }

        if (packed == 0) {
            break;
        }

        const auto elapsed =
            std::chrono::duration_cast<std::chrono::microseconds>(
                std::chrono::steady_clock::now() - started)
                .count();

        if (std::cmp_greater_equal(elapsed, budget_microseconds)) {
            break;
        }
    }

    settle_bake_cache(state);
}

void queue_prebake(text_engine_state &state) {
    std::vector<std::uint32_t> queue = state.prebake_codepoints;

    std::ranges::copy(std::views::iota(0x20U, 0x7FU),
                      std::back_inserter(queue));

    for (std::size_t offset = 0; offset < interface_symbols.size();) {
        const utf8_codepoint decoded = utf8_decode(interface_symbols, offset);
        queue.push_back(decoded.code);
        offset += decoded.length;
    }

    std::ranges::sort(queue);
    queue.erase(std::ranges::unique(queue).begin(), queue.end());

    state.prebake_total = 0;
    state.prebake_done = 0;

    font_bake_cache &cache = state.bake_cache;
    std::size_t applied = 0;

    for (const std::uint32_t codepoint : queue) {
        if (codepoint == '\n' || codepoint == '\r' || codepoint == '\t') {
            continue;
        }

        for (const font_face role : baked_faces) {
            const font_face face = state.rasterizer.canonical_face(role);
            const std::uint64_t key = glyph_key(face, codepoint);

            if (face != role || state.glyphs.contains(key)) {
                continue;
            }

            if (!cache.finalized) {
                cache.wanted.insert(key);
            }

            // A cached glyph reaches the atlas synchronously during the
            // startup call, before anything is on screen, so the upload costs
            // no frame the player would otherwise watch.
            const auto stored = cache.entries.find(key);

            if (stored != cache.entries.end()) {
                store_glyph(state, stored->second);
                ++applied;
                continue;
            }

            state.prebaker.request(face, codepoint);
            ++state.prebake_total;
        }
    }

    cache.ready = cache.disk_hit && !cache.dirty && state.prebake_total == 0U &&
                  applied > 0U && !state.atlas_full;

    settle_bake_cache(state);
}

void rebuild_atlas(text_engine_state &state) {
    if (!state.atlas_full) {
        return;
    }

    // Reopening at a frame boundary is what makes this safe: no geometry that
    // is about to be recorded still refers to the old pages.
    state.atlas.reset();
    state.glyphs.clear();
    state.atlas_full = false;

    // Nothing to re-queue while no page exists; glyphs requested by the frames
    // that follow make the atlas try to open one again.
    if (state.atlas.page_count() == 0) {
        return;
    }

    queue_prebake(state);
}
} // namespace manotete::engine::ui::text_detail
