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
#include <scope_guard.hpp>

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
#include "manotete/game/net/snapshot_archive_loader.h"

namespace manotete::game::net {
namespace {
script_error
extract_snapshot_files(const script_snapshot_job &job,
                       std::span<const detail::snapshot_member> data_files) {
    if (engine::platform::file::file_io::is_directory(job.root)) {
        engine::platform::file::file_io::remove_tree_quiet(job.root);
    }

    if (!engine::platform::file::file_io::make_dir(job.root)) {
        return script_error::StorageFailed;
    }

    for (const detail::snapshot_member &member : data_files) {
        const std::string path = engine::platform::file::join(
            {.directory = job.root, .name = member.rel});

        const std::size_t slash = path.find_last_of('/');

        if (slash != std::string::npos &&
            !engine::platform::file::file_io::make_dir(path.substr(0, slash))) {
            return script_error::StorageFailed;
        }

        if (!engine::platform::file::file_io::write(path, member.bytes->data(),
                                                    member.bytes->size())) {
            return script_error::StorageFailed;
        }
    }

    return script_error::None;
}

script_snapshot_result run_snapshot_job_impl(const script_snapshot_job &job) {
    script_snapshot_result result;

    // The extraction root is removed unless the job hands its result on.
    auto root_guard = sg::make_scope_guard(
        [&] { engine::platform::file::file_io::remove_tree_quiet(job.root); });

    result.name = job.name;
    result.generation = job.generation;
    result.uploader = job.uploader;
    result.reason = script_error::SnapshotInvalid;

    try {
        detail::snapshot_archive_scan scan;

        script_error reason = detail::snapshot_archive_loader::scan(job, scan);

        if (reason == script_error::None) {
            reason = extract_snapshot_files(job, scan.data_files);
        }

        std::shared_ptr<data::store> store;
        const data::script_document *document = nullptr;
        std::uint32_t lines = 0;

        if (reason == script_error::None) {
            reason = detail::snapshot_archive_loader::load_documents(
                job.root, store, document, lines, scan.script_id);
        }

        std::vector<script_publish_file> files;

        if (reason == script_error::None) {
            reason = detail::snapshot_archive_loader::derive_files(
                *store, *document, files);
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
        engine::platform::file::file_io::remove_tree_quiet(job.root);
    }

    root_guard.dismiss();

    return result;
}
} // namespace

namespace server_detail {
script_snapshot_result run_snapshot_job(const script_snapshot_job &job) {
    return run_snapshot_job_impl(job);
}
} // namespace server_detail
} // namespace manotete::game::net
