#include <algorithm>
#include <bit>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <format>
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
#include <utility>
#include <vector>

#include "manotete/engine/core/utf8.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/paths.h"
#include "manotete/engine/ui/font_bake_cache.h"
#include "manotete/engine/ui/glyph_key.h"
#include "manotete/engine/ui/text_engine_state.h"

namespace manotete::engine::ui {
namespace {
constexpr std::string_view bake_file_pattern = "fontbake-*.bin";

/// A file larger than a whole startup bake could ever produce is not ours, and
/// reading it would risk a device with little free space.
constexpr std::uint64_t bake_max_file_bytes = 32ULL * 1024ULL * 1024ULL;

/// A previous fingerprint's files kept after a prune, so a quick rollback of
/// the game or its fonts hits the cache again instead of rebaking.
constexpr std::size_t bake_keep_previous = 2;

struct bake_cache_helpers {
    static std::string bake_file_name(std::uint64_t fingerprint) {
        return "fontbake-" + std::format("{:016x}", fingerprint) + ".bin";
    }

    static std::string_view bake_file_tail(std::string_view path) {
        const std::size_t slash = path.find_last_of("/\\");
        return slash == std::string_view::npos ? path : path.substr(slash + 1U);
    }

    /// The entries of this fingerprint's file, or nothing. A file that fails to
    /// decode is removed here so the completed bake rewrites it cleanly instead
    /// of a half-written one being retried on every launch.
    /// @throws std::bad_alloc when a container or string grows.
    static std::optional<std::unordered_map<std::uint64_t, baked_glyph>>
    read_bake_entries(const std::string &path, std::uint64_t fingerprint) {
        if (path.empty()) {
            return std::nullopt;
        }

        const auto size = platform::file::file_io::size(path);

        if (!size.has_value() || *size == 0U || *size > bake_max_file_bytes) {
            if (size.has_value()) {
                platform::file::file_io::remove_quiet(path);
            }

            return std::nullopt;
        }

        std::vector<std::uint8_t> bytes;

        try {
            bytes = platform::file::file_io::read(path);
        } catch (const std::runtime_error &) {
            return std::nullopt;
        }

        auto decoded = font_bake_decode(
            fingerprint, std::as_bytes(std::span<const std::uint8_t>{bytes}));

        if (!decoded.has_value() || decoded->empty()) {
            platform::file::file_io::remove_quiet(path);
            return std::nullopt;
        }

        return decoded;
    }

    /// Keeps this fingerprint's file plus the most recently touched few, so an
    /// update loop does not leave a stale file for every version forever.
    /// @throws std::bad_alloc when a container or string grows.
    static void prune_bake_cache(const std::string &directory,
                                 const std::string &keep) {
        const std::vector<std::string> names = platform::file::file_io::entries(
            directory, bake_file_pattern, platform::file::entry_filter::Files);

        struct stale_file {
            std::string name;
            std::int64_t modified = 0;
        };

        std::vector<stale_file> others;

        for (const std::string &name : names) {
            if (name == bake_cache_helpers::bake_file_tail(keep)) {
                continue;
            }

            others.push_back({
                .name = name,
                .modified = platform::file::file_io::modified(
                                platform::file::join(
                                    {.directory = directory, .name = name}))
                                .value_or(0),
            });
        }

        std::ranges::sort(others, std::ranges::greater{},
                          &stale_file::modified);

        for (std::size_t index = bake_keep_previous; index < others.size();
             ++index) {
            platform::file::file_io::remove_quiet(platform::file::join(
                {.directory = directory, .name = others.at(index).name}));
        }
    }

    /// The four values one bake save carries; heap-allocated so the worker's
    /// task copy of the job can never throw.
    struct bake_save_job {
        std::unordered_map<std::uint64_t, baked_glyph> entries;
        std::string path;
        std::string directory;
        std::uint64_t fingerprint = 0;
    };

    static void run_bake_save(const bake_save_job &job) noexcept {
        std::string staged;

        try {
            const std::vector<std::uint8_t> bytes =
                font_bake_encode(job.fingerprint, job.entries);

            if (bytes.empty()) {
                return;
            }

            staged = platform::file::file_io::temp_path(job.path);

            const std::string_view blob{
                std::bit_cast<const char *>(
                    std::bit_cast<std::uintptr_t>(bytes.data())),
                bytes.size()};

            if (platform::file::file_io::write_text_quiet(staged, blob) &&
                platform::file::file_io::rename(
                    {.source = staged, .destination = job.path})) {
                bake_cache_helpers::prune_bake_cache(job.directory, job.path);
            } else {
                platform::file::file_io::remove_quiet(staged);
            }
        } catch (...) {
            if (!staged.empty()) {
                platform::file::file_io::remove_quiet(staged);
            }
        }
    }

    /// Serializes, compresses, stage-writes and prunes on one worker: a startup
    /// bake file is tens of megabytes raw, far too much to put on the frame the
    /// menu begins to fade in on.
    /// @throws std::bad_alloc when a container or string grows.
    static void store_font_bake_cache(font_bake_cache &cache) {
        if (cache.directory.empty() || cache.path.empty() ||
            cache.entries.empty()) {
            return;
        }

        auto job = std::make_shared<bake_save_job>();

        job->entries = std::move(cache.entries);
        job->path = cache.path;
        job->directory = cache.directory;
        job->fingerprint = cache.fingerprint;

        cache.saver.start(
            [job]() noexcept { bake_cache_helpers::run_bake_save(*job); });
    }

    /// Reads this fingerprint's cache file, if the platform gave us a user data
    /// directory at all; losing it only costs the cache, never the launch.
    /// @throws std::bad_alloc when a container or string grows.
    static font_bake_cache make_font_bake_cache(const font_set &fonts) {
        const std::string user = platform::paths::pref_directory();

        const std::uint64_t fingerprint =
            font_bake_fingerprint(fonts, MANOTETE_PROJECT_VERSION);

        std::string directory;
        std::string path;

        if (!user.empty()) {
            directory = platform::file::join(
                {.directory = user, .name = "cache/fonts"});

            platform::file::file_io::make_dir(directory);

            path = platform::file::join({
                .directory = directory,
                .name = bake_cache_helpers::bake_file_name(fingerprint),
            });
        }

        auto entries = bake_cache_helpers::read_bake_entries(path, fingerprint);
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
};
} // namespace
} // namespace manotete::engine::ui

namespace manotete::engine::ui::text_detail {
namespace {
/// Symbols the interface can print besides the localized text itself.
constexpr std::string_view interface_symbols =
    "×÷±°·—–…‘’“”«»※←→↑↓▲▼◀▶●○■□★☆✓～";

using core::utf8_codepoint;
using core::utf8_decode;

/// The glyph cache converges on what the screens actually print; the budget
/// is set so the survivors of a rebuild still repack comfortably inside the
/// atlas even when every glyph bakes at its largest rendered side.
constexpr std::size_t glyph_cache_limit = 1536;

struct glyphs_helpers {
    /// Records this use of one glyph; the stamps are unique ticks, so the
    /// coldest entries of the cache can be picked without a full sort.
    static void stamp_glyph(text_engine_state &state, std::uint64_t key) {
        state.glyph_used[key] = ++state.glyph_clock;
    }

    /// Once the startup set has settled, the cache may not outgrow its budget:
    /// an evicted glyph re-bakes on demand like any cold one, so the map tracks
    /// the working set instead of every code point the game ever printed.
    /// @throws std::bad_alloc when a container or string grows.
    static void prune_glyphs(text_engine_state &state) {
        if (!state.bake_cache.finalized ||
            state.glyphs.size() <= glyph_cache_limit) {
            return;
        }

        const std::size_t excess = state.glyphs.size() - glyph_cache_limit;

        std::vector<std::uint64_t> stamps;

        stamps.reserve(state.glyph_used.size());

        for (const auto &entry : state.glyph_used) {
            stamps.push_back(entry.second);
        }

        const std::ptrdiff_t cut = static_cast<std::ptrdiff_t>(excess) - 1;

        std::nth_element(stamps.begin(), stamps.begin() + cut, stamps.end());

        const std::uint64_t threshold = stamps.at(excess - 1);

        std::vector<std::uint64_t> evicted;

        for (const auto &entry : state.glyph_used) {
            if (entry.second <= threshold) {
                state.glyphs.erase(entry.first);
                evicted.push_back(entry.first);
            }
        }

        for (const std::uint64_t key : evicted) {
            state.glyph_used.erase(key);
        }
    }

    /// Stores one finished glyph: a placeholder already in the table is
    /// overwritten in place, every other glyph is inserted and the cache pruned
    /// to its budget.
    static text_glyph &finish_glyph(text_engine_state &state, std::uint64_t key,
                                    const text_glyph &glyph,
                                    text_glyph *placeholder) {
        if (placeholder != nullptr) {
            *placeholder = glyph;
            return *placeholder;
        }

        const auto stored = state.glyphs.try_emplace(key, glyph).first;

        glyphs_helpers::prune_glyphs(state);

        return stored->second;
    }

    /// The keys of the newest half of the cache; `rebuild_atlas` re-queues
    /// these instead of the whole startup table, which is what keeps one
    /// rebuild from racing the atlas straight back into another full reset.
    /// @throws std::bad_alloc when a container or string grows.
    static std::vector<std::uint64_t>
    hottest_glyphs(const text_engine_state &state) {
        std::vector<std::pair<std::uint64_t, std::uint64_t>> used;

        used.reserve(state.glyph_used.size());

        for (const auto &entry : state.glyph_used) {
            const auto glyph = state.glyphs.find(entry.first);

            if (glyph != state.glyphs.end() && glyph->second.visible) {
                used.emplace_back(entry.first, entry.second);
            }
        }

        const std::size_t keep = used.size() - (used.size() / 2U);

        std::partial_sort(
            used.begin(), used.begin() + static_cast<std::ptrdiff_t>(keep),
            used.end(),
            [](const std::pair<std::uint64_t, std::uint64_t> &left,
               const std::pair<std::uint64_t, std::uint64_t> &right) {
                return left.second > right.second;
            });

        std::vector<std::uint64_t> keys;

        keys.reserve(keep);

        for (std::size_t entry = 0; entry < keep; ++entry) {
            keys.push_back(used.at(entry).first);
        }

        return keys;
    }

    /// Ends the cache's life with the startup set: once every queued glyph has
    /// reached the atlas the file is written from the worker thread and the
    /// texel copy held for the save goes away; glyphs the player prints later
    /// keep baking on demand exactly as before the cache existed.
    static void settle_bake_cache(text_engine_state &state) {
        font_bake_cache &cache = state.bake_cache;

        if (cache.finalized || state.prebake_done < state.prebake_total) {
            return;
        }

        cache.finalized = true;

        if (cache.dirty) {
            bake_cache_helpers::store_font_bake_cache(cache);
        }

        cache.entries = {};
        cache.wanted = {};
    }

    /// The shared body of both store_glyph overloads: `steal` names the glyph
    /// the startup save may take its texels from by move, or null to copy them
    /// out of `baked`, which still belongs to the caller.
    /// @throws std::bad_alloc when a container or string grows.
    static text_glyph &store_baked_glyph(text_engine_state &state,
                                         const baked_glyph &baked,
                                         baked_glyph *steal) {
        const std::uint64_t key = glyph_key(baked.face, baked.codepoint);
        auto &glyphs = state.glyphs;
        const auto cached = glyphs.find(key);

        glyphs_helpers::stamp_glyph(state, key);

        // Every bake of a startup-set glyph keeps its texels, including one an
        // earlier dedup already packed: the save wants the whole set even when
        // the atlas deduplicates the work. It runs once the last read of the
        // bake is done, so the texels can move straight into the save.
        const auto keep_texels = [&state, &baked, key, steal] {
            font_bake_cache &cache = state.bake_cache;

            if (cache.finalized || !cache.wanted.contains(key)) {
                return;
            }

            const bool inserted =
                steal != nullptr
                    ? cache.entries.try_emplace(key, std::move(*steal)).second
                    : cache.entries.try_emplace(key, baked).second;

            if (inserted) {
                cache.dirty = true;
            }
        };

        text_glyph *placeholder = nullptr;

        if (cached != glyphs.end()) {
            if (cached->second.visible || !baked.visible) {
                keep_texels();
                return cached->second;
            }

            placeholder = &cached->second;
        }

        text_glyph glyph;

        glyph.advance = baked.advance;

        if (!baked.visible) {
            keep_texels();
            return glyphs_helpers::finish_glyph(state, key, glyph, placeholder);
        }

        atlas_slot slot;

        const texel_extent extent{
            .width = baked.texel_width,
            .height = baked.texel_height,
        };

        if (!state.atlas.reserve(extent, slot)) {
            // Only a glyph that could fit a fresh page is worth retrying; one
            // that is larger than a page would fail the same way on every
            // rebuild, and must not clear a rebuild another glyph already asked
            // for.
            state.atlas_full = state.atlas_full || text_atlas::holds(extent);
            keep_texels();
            return glyphs_helpers::finish_glyph(state, key, glyph, placeholder);
        }

        state.atlas.upload(slot, extent,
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

        keep_texels();
        return glyphs_helpers::finish_glyph(state, key, glyph, placeholder);
    }
};
} // namespace

text_engine_state
text_engine_state::make_text_engine_state(gpu::renderer &target) {
    const auto fonts = std::make_shared<font_set>(load_font_set());

    const int workers = std::clamp(
        static_cast<int>(std::thread::hardware_concurrency()) - 1, 1, 4);

    return text_engine_state{
        .rasterizer = text_rasterizer(fonts),
        .atlas = text_atlas(target),
        .prebaker = text_prebaker(workers, fonts),
        .bake_cache = bake_cache_helpers::make_font_bake_cache(*fonts),
        .glyphs = {},
        .glyph_used = {},
        .glyph_clock = 0,

        .layouts = {},
        .prebake_codepoints = {},

        .scale = 1.0F,
        .prebake_total = 0,
        .prebake_done = 0,
        .layout_clock = 0,
        .atlas_full = false,
    };
}

text_glyph &text_engine_state::store_glyph(const baked_glyph &baked) {
    auto &state = *this;
    return glyphs_helpers::store_baked_glyph(state, baked, nullptr);
}

// The rvalue is consumed through `steal` inside the helper; the caller only
// hands over its address so the texels can move once the bake is kept.
// NOLINTNEXTLINE(cppcoreguidelines-rvalue-reference-param-not-moved)
text_glyph &text_engine_state::store_glyph(baked_glyph &&baked) {
    auto &state = *this;
    return glyphs_helpers::store_baked_glyph(state, baked, &baked);
}

text_glyph &text_engine_state::bake_glyph(font_face face,
                                          std::uint32_t codepoint) {
    auto &state = *this;
    const std::uint64_t key = glyph_key(face, codepoint);
    const auto cached = state.glyphs.find(key);

    if (cached != state.glyphs.end()) {
        glyphs_helpers::stamp_glyph(state, key);
        return cached->second;
    }

    // The advance comes from metrics alone, so the layout is final at once and
    // only the image is still missing: the glyph appears a frame or two later
    // instead of stalling the frame that first printed it.
    text_glyph placeholder;

    placeholder.advance = state.rasterizer.advance_em(face, codepoint);

    state.prebaker.request(face, codepoint);

    const auto stored = state.glyphs.emplace(key, placeholder).first;

    glyphs_helpers::stamp_glyph(state, key);

    glyphs_helpers::prune_glyphs(state);

    return stored->second;
}

text_glyph &text_engine_state::bake_glyph_now(font_face face,
                                              std::uint32_t codepoint) {
    auto &state = *this;
    const std::uint64_t key = glyph_key(face, codepoint);
    const auto cached = state.glyphs.find(key);

    if (cached != state.glyphs.end()) {
        glyphs_helpers::stamp_glyph(state, key);
        return cached->second;
    }

    baked_glyph baked;

    baked.face = face;
    baked.codepoint = codepoint;
    baked.advance = 0.5F;

    if (!state.rasterizer.bake(face, codepoint, baked)) {
        baked.visible = false;
    }

    return store_glyph(std::move(baked));
}

float text_engine_state::advance_of(font_face face, std::uint32_t codepoint,
                                    float size) {
    return bake_glyph(face, codepoint).advance * size;
}

float text_engine_state::natural_line_height(font_face face, float size) const {
    const float height =
        (rasterizer.ascent_em(face) + rasterizer.descent_em(face)) * size;

    return std::max(height, size * wide_line_ratio);
}

void text_engine_state::drain_glyphs(std::uint64_t budget_microseconds) {
    auto &state = *this;
    const auto started = std::chrono::steady_clock::now();

    while (true) {
        std::size_t packed = 0;

        while (packed < pack_batch_size) {
            std::optional<baked_glyph> taken = state.prebaker.take();

            if (!taken.has_value()) {
                break;
            }

            store_glyph(std::move(*taken));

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

    glyphs_helpers::settle_bake_cache(state);
}

void text_engine_state::queue_prebake() {
    auto &state = *this;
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
                store_glyph(stored->second);
                ++applied;
                continue;
            }

            state.prebaker.request(face, codepoint);
            ++state.prebake_total;
        }
    }

    cache.ready = cache.disk_hit && !cache.dirty && state.prebake_total == 0U &&
                  applied > 0U && !state.atlas_full;

    glyphs_helpers::settle_bake_cache(state);
}

void text_engine_state::rebuild_atlas() {
    auto &state = *this;

    if (!state.atlas_full) {
        return;
    }

    // A reset drops every rect, so no cached entry survives it; the hot half of
    // the working set is what comes back, queued through the same budgeted
    // drain as any other bake, instead of the whole startup table at once.
    const std::vector<std::uint64_t> hot =
        glyphs_helpers::hottest_glyphs(state);

    // Reopening at a frame boundary is what makes this safe: no geometry that
    // is about to be recorded still refers to the old pages.
    state.atlas.reset();
    state.glyphs.clear();
    state.glyph_used.clear();
    state.atlas_full = false;

    // Nothing to re-queue while no page exists; glyphs requested by the frames
    // that follow make the atlas try to open one again.
    if (state.atlas.page_count() == 0) {
        return;
    }

    for (const std::uint64_t key : hot) {
        const auto face =
            static_cast<font_face>(static_cast<std::uint8_t>(key >> 32U));

        const auto codepoint = static_cast<std::uint32_t>(key);

        state.prebaker.request(face, codepoint);
        ++state.prebake_total;
    }
}
} // namespace manotete::engine::ui::text_detail
