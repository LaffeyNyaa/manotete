#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <memory>
#include <new>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "manotete/engine/core/bytes.h"
#include "manotete/engine/core/sha256.h"
#include "manotete/engine/platform/archive.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/data/store.h"
#include "manotete/game/net/protocol_wire.h"
#include "manotete/game/net/script_host.h"
#include "manotete/game/net/server_internal.h"

namespace manotete::game::net {
namespace {
constexpr std::string_view snapshot_manifest_name = "snapshot.json";

constexpr std::string_view snapshot_data_prefix = "data/";

constexpr int snapshot_manifest_version = 1;

/// The manifest holds two tiny JSON fields, so its own bound stops a crafted
/// archive from turning the header into a second bulk payload.
constexpr std::size_t snapshot_manifest_bytes = 64ULL * 1024ULL;

/// The ZIP end record is a 22-byte header plus a 16-bit-bounded comment, so
/// the preflight never reads more than this tail of the archive.
constexpr std::size_t snapshot_eocd_search_bytes = 22U + 65535U;

constexpr std::size_t snapshot_max_entries = 4096;

constexpr std::uint64_t snapshot_max_total_bytes = 256ULL * 1024ULL * 1024ULL;

/// One archive member's path below `data/` and the bytes read for it.
struct snapshot_member {
    std::string rel;
    const std::vector<std::uint8_t> *bytes = nullptr;
};

/// Removes the extraction root a snapshot job created unless the job hands its
/// result on, so an early validation failure leaves nothing behind on disk.
struct snapshot_root_guard {
    std::string path;
    bool keep = false;

    explicit snapshot_root_guard(std::string path_in)
        : path(std::move(path_in)) {}

    snapshot_root_guard(const snapshot_root_guard &) = delete;
    snapshot_root_guard &operator=(const snapshot_root_guard &) = delete;
    snapshot_root_guard(snapshot_root_guard &&) = delete;
    snapshot_root_guard &operator=(snapshot_root_guard &&) = delete;

    ~snapshot_root_guard() {
        if (!keep) {
            engine::platform::file::remove_tree_quiet(path);
        }
    }
};

std::uint16_t le16(std::span<const std::uint8_t> bytes, std::size_t offset) {
    return engine::core::get_u16_le(bytes.subspan(offset).data());
}

std::uint32_t le32(std::span<const std::uint8_t> bytes, std::size_t offset) {
    return engine::core::get_u32_le(bytes.subspan(offset).data());
}

bool snapshot_manifest_id(const std::vector<std::uint8_t> &bytes,
                          std::string &script_id) {
    try {
        const nlohmann::json document =
            nlohmann::json::parse(bytes.begin(), bytes.end());

        if (!document.is_object()) {
            return false;
        }

        const auto version = document.find("version");

        if (version == document.end() || !version->is_number_integer() ||
            version->get<int>() != snapshot_manifest_version) {
            return false;
        }

        const auto id = document.find("script_id");

        if (id == document.end() || !id->is_string()) {
            return false;
        }

        const std::string value = id->get<std::string>();
        const std::string_view text{value};

        if (text.empty() || text == "." || text == ".." ||
            text.find_first_of("/\\:") != std::string_view::npos) {
            return false;
        }

        script_id = value;
        return true;
    } catch (const std::exception &) {
        return false;
    }
}

/// The archive reader can inflate up to its own 2 GiB ceiling, far above what
/// any room snapshot may carry. Declared sizes are judged from the central
/// directory first so a crafted upload is refused before it is inflated; an
/// unreadable directory is left for the reader, which reports it as invalid.
bool snapshot_archive_exceeds_bounds(const std::string &path) {
    const std::optional<std::size_t> file_size =
        engine::platform::file::size(path);

    if (!file_size || *file_size < 22) {
        return false;
    }

    const std::size_t window =
        std::min<std::size_t>(*file_size, snapshot_eocd_search_bytes);

    std::vector<std::uint8_t> tail(window);

    if (!engine::platform::file::read_range(
            path, static_cast<std::uint64_t>(*file_size) - window, tail.data(),
            tail.size())) {
        return false;
    }

    std::size_t eocd = std::string::npos;

    for (std::size_t index = tail.size(); index >= 22; --index) {
        const std::size_t candidate = index - 22;

        if (le32(tail, candidate) != 0x06054b50U) {
            continue;
        }

        const std::size_t comment = le16(tail, candidate + 20);

        if (candidate + 22 + comment == tail.size()) {
            eocd = candidate;
            break;
        }
    }

    if (eocd == std::string::npos) {
        return false;
    }

    if (le16(tail, eocd + 4) != 0 || le16(tail, eocd + 6) != 0 ||
        le16(tail, eocd + 8) != le16(tail, eocd + 10)) {
        return false;
    }

    const std::uint16_t entry_count = le16(tail, eocd + 10);

    if (entry_count > snapshot_max_entries) {
        return true;
    }

    const std::uint64_t central_offset = le32(tail, eocd + 16);
    const std::uint64_t central_size = le32(tail, eocd + 12);

    const std::uint64_t eocd_offset =
        static_cast<std::uint64_t>(*file_size) - window + eocd;

    if (central_offset + central_size > eocd_offset) {
        return false;
    }

    const std::unique_ptr<engine::platform::file::stream> stream =
        engine::platform::file::stream::open(path);

    if (stream == nullptr) {
        return false;
    }

    std::uint64_t total = 0;
    std::uint64_t cursor = central_offset;

    for (std::uint32_t index = 0; index < entry_count; ++index) {
        std::array<std::uint8_t, 46> header{};

        if (!stream->read_at(cursor, header.data(), header.size()) ||
            le32(header, 0) != 0x02014b50U) {
            return false;
        }

        total += le32(header, 24);

        if (total > snapshot_max_total_bytes) {
            return true;
        }

        cursor += 46 + le16(header, 28) + le16(header, 30) + le16(header, 32);
    }

    return false;
}

/// The archive members a validated upload carries: the manifest's script id
/// and the data files whose bytes the extraction writes.
struct snapshot_archive_scan {
    std::vector<engine::platform::archive::entry> entries;
    std::vector<snapshot_member> data_files;
    std::string script_id;
};

script_error
take_snapshot_manifest(const engine::platform::archive::entry &entry,
                       bool &has_manifest, std::vector<std::uint8_t> &manifest,
                       std::uint64_t &total_bytes) {
    if (has_manifest) {
        return script_error::SnapshotInvalid;
    }

    if (entry.bytes.size() > snapshot_manifest_bytes) {
        return script_error::SnapshotTooLarge;
    }

    total_bytes += entry.bytes.size();

    if (total_bytes > snapshot_max_total_bytes) {
        return script_error::SnapshotTooLarge;
    }

    has_manifest = true;
    manifest = entry.bytes;
    return script_error::None;
}

script_error take_snapshot_data(const engine::platform::archive::entry &entry,
                                std::unordered_set<std::string> &seen,
                                std::vector<snapshot_member> &data_files,
                                std::uint64_t &total_bytes) {
    if (!entry.name.starts_with(snapshot_data_prefix)) {
        return script_error::SnapshotInvalid;
    }

    const std::string_view rel_view =
        std::string_view{entry.name}.substr(snapshot_data_prefix.size());

    if (rel_view.empty() || rel_view.find('\\') != std::string_view::npos) {
        return script_error::SnapshotInvalid;
    }

    const std::string rel{rel_view};

    if (!engine::platform::archive::safe_relative(rel) ||
        !seen.insert(rel).second) {
        return script_error::SnapshotInvalid;
    }

    if (entry.bytes.empty()) {
        return script_error::SnapshotInvalid;
    }

    if (static_cast<std::uint64_t>(entry.bytes.size()) > max_offer_bytes) {
        return script_error::SnapshotTooLarge;
    }

    total_bytes += entry.bytes.size();

    if (total_bytes > snapshot_max_total_bytes) {
        return script_error::SnapshotTooLarge;
    }

    data_files.push_back({.rel = rel, .bytes = &entry.bytes});
    return script_error::None;
}

script_error scan_snapshot_archive(const script_snapshot_job &job,
                                   snapshot_archive_scan &scan) {
    if (snapshot_archive_exceeds_bounds(job.archive_path)) {
        return script_error::SnapshotTooLarge;
    }

    if (!engine::platform::archive::read(job.archive_path, scan.entries)) {
        return script_error::SnapshotInvalid;
    }

    if (scan.entries.size() > snapshot_max_entries) {
        return script_error::SnapshotTooLarge;
    }

    std::unordered_set<std::string> seen;
    std::vector<std::uint8_t> manifest;
    bool has_manifest = false;
    std::uint64_t total_bytes = 0;

    for (const engine::platform::archive::entry &entry : scan.entries) {
        script_error reason = script_error::SnapshotInvalid;

        if (entry.name == snapshot_manifest_name) {
            reason = take_snapshot_manifest(entry, has_manifest, manifest,
                                            total_bytes);
        } else {
            reason =
                take_snapshot_data(entry, seen, scan.data_files, total_bytes);
        }

        if (reason != script_error::None) {
            return reason;
        }
    }

    if (!has_manifest || !snapshot_manifest_id(manifest, scan.script_id)) {
        return script_error::SnapshotInvalid;
    }

    return script_error::None;
}

script_error
extract_snapshot_files(const script_snapshot_job &job,
                       std::span<const snapshot_member> data_files) {
    if (engine::platform::file::is_directory(job.root)) {
        engine::platform::file::remove_tree_quiet(job.root);
    }

    if (!engine::platform::file::make_dir(job.root)) {
        return script_error::StorageFailed;
    }

    for (const snapshot_member &member : data_files) {
        const std::string path = engine::platform::file::join(
            {.directory = job.root, .name = member.rel});

        const std::size_t slash = path.find_last_of('/');

        if (slash != std::string::npos &&
            !engine::platform::file::make_dir(path.substr(0, slash))) {
            return script_error::StorageFailed;
        }

        if (!engine::platform::file::write(path, member.bytes->data(),
                                           member.bytes->size())) {
            return script_error::StorageFailed;
        }
    }

    return script_error::None;
}

script_error load_snapshot_documents(const std::string &root,
                                     std::shared_ptr<data::store> &store,
                                     const data::script_document *&document,
                                     std::uint32_t &lines,
                                     const std::string &script_id) {
    try {
        store = std::make_shared<data::store>(root);
    } catch (const std::exception &) {
        return script_error::SnapshotInvalid;
    }

    for (const data::script_document &candidate : store->scripts()) {
        if (candidate.id == script_id) {
            document = &candidate;
            break;
        }
    }

    if (document == nullptr) {
        return script_error::SnapshotInvalid;
    }

    for (const data::script_scene_entry &scene_entry : document->scenes) {
        lines += static_cast<std::uint32_t>(scene_entry.lines.size());
    }

    return lines == 0 ? script_error::SnapshotInvalid : script_error::None;
}

script_error derive_snapshot_files(const data::store &store,
                                   const data::script_document &document,
                                   std::vector<script_publish_file> &files) {
    files = server_detail::script_asset_files(store, document);

    if (files.empty()) {
        return script_error::SnapshotInvalid;
    }

    for (script_publish_file &file : files) {
        if (file.rel.empty() || file.rel.find('\\') != std::string_view::npos ||
            !engine::platform::archive::safe_relative(file.rel)) {
            return script_error::SnapshotInvalid;
        }

        const std::optional<std::size_t> size =
            engine::platform::file::size(file.path);

        if (!size || *size == 0) {
            return script_error::SnapshotInvalid;
        }

        if (static_cast<std::uint64_t>(*size) > max_offer_bytes) {
            return script_error::SnapshotTooLarge;
        }

        const engine::core::sha256_digest digest =
            engine::core::sha256_file(file.path);

        std::ranges::copy(digest, file.digest.begin());

        file.size = static_cast<std::uint32_t>(*size);
        file.ok = true;
    }

    return script_error::None;
}

/// Reads one snapshot archive, extracts it into the job's fresh root, loads the
/// data store from it and derives the files the room has to catalog. Runs on a
/// worker, so every answer travels back in the result and nothing escapes.
script_snapshot_result run_snapshot_job_impl(const script_snapshot_job &job) {
    script_snapshot_result result;

    snapshot_root_guard root_guard{job.root};

    result.name = job.name;
    result.generation = job.generation;
    result.uploader = job.uploader;
    result.reason = script_error::SnapshotInvalid;

    try {
        snapshot_archive_scan scan;

        script_error reason = scan_snapshot_archive(job, scan);

        if (reason == script_error::None) {
            reason = extract_snapshot_files(job, scan.data_files);
        }

        std::shared_ptr<data::store> store;
        const data::script_document *document = nullptr;
        std::uint32_t lines = 0;

        if (reason == script_error::None) {
            reason = load_snapshot_documents(job.root, store, document, lines,
                                             scan.script_id);
        }

        std::vector<script_publish_file> files;

        if (reason == script_error::None) {
            reason = derive_snapshot_files(*store, *document, files);
        }

        if (reason != script_error::None) {
            result.reason = reason;
        } else {
            result.scenes = static_cast<std::uint32_t>(document->scenes.size());
            result.lines = lines;
            result.script_id = scan.script_id;
            result.store = std::move(store);
            result.files = std::move(files);
            result.reason = script_error::None;
        }
    } catch (const std::bad_alloc &) {
        result.reason = script_error::StorageFailed;
    } catch (const std::exception &) {
        result.reason = script_error::SnapshotInvalid;
    } catch (...) {
        result.reason = script_error::SnapshotInvalid;
    }

    if (result.reason != script_error::None) {
        result.store.reset();
        result.files.clear();
        engine::platform::file::remove_tree_quiet(job.root);
    }

    root_guard.keep = true;

    return result;
}
} // namespace

namespace server_detail {
script_snapshot_result run_snapshot_job(const script_snapshot_job &job) {
    return run_snapshot_job_impl(job);
}
} // namespace server_detail
} // namespace manotete::game::net
