#include "manotete/engine/ui/font_bake_store.h"

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <format>
#include <memory>
#include <optional>
#include <ranges>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/paths.h"

namespace manotete::engine::ui {
namespace {
/// One cache file the prune may remove, with the touch time that decides
/// whether it survives. Bundled so the sort key cannot drift from its name.
struct stale_file {
    std::string name;
    std::int64_t modified = 0;
};

constexpr std::string_view bake_file_pattern = "fontbake-*.bin";

/// A file larger than a whole startup bake could ever produce is not ours, and
/// reading it would risk a device with little free space.
constexpr std::uint64_t bake_max_file_bytes = 32ULL * 1024ULL * 1024ULL;

/// A previous fingerprint's files kept after a prune, so a quick rollback of
/// the game or its fonts hits the cache again instead of rebaking.
constexpr std::size_t bake_keep_previous = 2;
} // namespace

void font_bake_store::run_bake_save(const bake_save_job &job) noexcept {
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
            font_bake_store::prune({
                .directory = job.directory,
                .keep = job.path,
            });
        } else {
            platform::file::file_io::remove_quiet(staged);
        }
    } catch (...) {
        if (!staged.empty()) {
            platform::file::file_io::remove_quiet(staged);
        }
    }
}

std::string font_bake_store::file_name(std::uint64_t fingerprint) {
    return "fontbake-" + std::format("{:016x}", fingerprint) + ".bin";
}

std::string_view font_bake_store::file_tail(std::string_view path) {
    const std::size_t slash = path.find_last_of("/\\");
    return slash == std::string_view::npos ? path : path.substr(slash + 1U);
}

std::optional<std::unordered_map<std::uint64_t, baked_glyph>>
font_bake_store::read_entries(const std::string &path,
                              std::uint64_t fingerprint) {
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

void font_bake_store::prune(const prune_request &request) {
    const std::vector<std::string> names =
        platform::file::file_io::entries(request.directory, bake_file_pattern,
                                         platform::file::entry_filter::Files);

    std::vector<stale_file> others;

    for (const std::string &name : names) {
        if (name == font_bake_store::file_tail(request.keep)) {
            continue;
        }

        others.push_back({
            .name = name,
            .modified = platform::file::file_io::modified(
                            platform::file::join(
                                {.directory = request.directory, .name = name}))
                            .value_or(0),
        });
    }

    std::ranges::sort(others, std::ranges::greater{}, &stale_file::modified);

    for (std::size_t index = bake_keep_previous; index < others.size();
         ++index) {
        platform::file::file_io::remove_quiet(platform::file::join(
            {.directory = request.directory, .name = others.at(index).name}));
    }
}

void font_bake_store::store(font_bake_cache &cache) {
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

font_bake_cache font_bake_store::make_cache(const font_set &fonts) {
    const std::string user = platform::paths::pref_directory();

    const std::uint64_t fingerprint =
        font_bake_fingerprint(fonts, MANOTETE_PROJECT_VERSION);

    std::string directory;
    std::string path;

    if (!user.empty()) {
        directory = platform::file::join({
            .directory = user,
            .name = "cache/fonts",
        });

        platform::file::file_io::make_dir(directory);

        path = platform::file::join({
            .directory = directory,
            .name = font_bake_store::file_name(fingerprint),
        });
    }

    auto entries = font_bake_store::read_entries(path, fingerprint);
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
} // namespace manotete::engine::ui
