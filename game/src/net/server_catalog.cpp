#include "manotete/game/net/server_catalog.h"

namespace manotete::game::net {
struct server_catalog::impl {
    std::vector<server_catalog_entry> catalog;
    std::vector<server_resource> resources;

    /// The open read handles of the files the room is streaming, keyed by path:
    /// reopening a cached file per chunk let the open cost dominate an
    /// eight-megabyte resource, and two peers asking for the same file share
    /// one handle because every read seeks before it reads.
    std::unordered_map<std::string,
                       std::unique_ptr<engine::platform::file::stream>>
        stream_handles;

    /// Bytes the room reserves across every partial upload right now; a file
    /// is reserved before its provider is asked, so a second provider cannot
    /// claim the budget the first one's buffer needs.
    std::size_t upload_bytes = 0;

    /// The last time the log reported an unavailable resource a peer asked for;
    /// a client repeats its request until the transfer starts, so one line per
    /// interval says the same thing without flooding the log.
    std::uint64_t need_warn_ticks = 0;

    /// The last time the log reported a cached file that could not be read; a
    /// client retries that transfer, so the warning follows the same interval
    /// instead of repeating every retry.
    std::uint64_t read_warn_ticks = 0;

    /// The last time the room pruned unreferenced resources.
    std::uint64_t reclaim_ticks = 0;

    /// Catalog and resource rows remembered from the last lookup, the way the
    /// client mirrors the room's catalog: re-scanning a table the size of a
    /// whole library once per offered file made every catalog burst quadratic.
    /// Rows shift when a peer's rows are pruned, so a recording only counts
    /// while its row still matches the key, and those two bulk removals
    /// rebuild the tables outright.
    mutable std::unordered_map<std::string, std::size_t> catalog_rows;

    mutable std::unordered_map<std::string, std::size_t> resource_rows;
    std::mutex reads_mutex;
    std::vector<std::shared_ptr<resource_read>> reads_done;
    std::vector<std::shared_ptr<resource_read>> reads_running;

    /// Host files hashing on a worker for publish_local_file; the main thread
    /// registers them in the room's catalog before the next update pass.
    std::mutex local_publish_mutex;

    std::deque<local_publish_result> local_publish_done;
};

server_catalog::server_catalog() : impl_(std::make_unique<impl>()) {}

server_catalog::~server_catalog() = default;

std::vector<server_catalog_entry> &server_catalog::catalog() {
    return impl_->catalog;
}

const std::vector<server_catalog_entry> &server_catalog::catalog() const {
    return impl_->catalog;
}

std::vector<server_resource> &server_catalog::resources() {
    return impl_->resources;
}

const std::vector<server_resource> &server_catalog::resources() const {
    return impl_->resources;
}

std::unordered_map<std::string,
                   std::unique_ptr<engine::platform::file::stream>> &
server_catalog::stream_handles() {
    return impl_->stream_handles;
}

const std::unordered_map<std::string,
                         std::unique_ptr<engine::platform::file::stream>> &
server_catalog::stream_handles() const {
    return impl_->stream_handles;
}

std::size_t &server_catalog::upload_bytes() { return impl_->upload_bytes; }

const std::size_t &server_catalog::upload_bytes() const {
    return impl_->upload_bytes;
}

std::uint64_t &server_catalog::need_warn_ticks() {
    return impl_->need_warn_ticks;
}

const std::uint64_t &server_catalog::need_warn_ticks() const {
    return impl_->need_warn_ticks;
}

std::uint64_t &server_catalog::read_warn_ticks() {
    return impl_->read_warn_ticks;
}

const std::uint64_t &server_catalog::read_warn_ticks() const {
    return impl_->read_warn_ticks;
}

std::uint64_t &server_catalog::reclaim_ticks() { return impl_->reclaim_ticks; }

const std::uint64_t &server_catalog::reclaim_ticks() const {
    return impl_->reclaim_ticks;
}

std::unordered_map<std::string, std::size_t> &server_catalog::catalog_rows() {
    return impl_->catalog_rows;
}

std::unordered_map<std::string, std::size_t> &
server_catalog::catalog_rows() const {
    return impl_->catalog_rows;
}

std::unordered_map<std::string, std::size_t> &server_catalog::resource_rows() {
    return impl_->resource_rows;
}

std::unordered_map<std::string, std::size_t> &
server_catalog::resource_rows() const {
    return impl_->resource_rows;
}

std::mutex &server_catalog::reads_mutex() { return impl_->reads_mutex; }

const std::mutex &server_catalog::reads_mutex() const {
    return impl_->reads_mutex;
}

std::vector<std::shared_ptr<resource_read>> &server_catalog::reads_done() {
    return impl_->reads_done;
}

const std::vector<std::shared_ptr<resource_read>> &
server_catalog::reads_done() const {
    return impl_->reads_done;
}

std::vector<std::shared_ptr<resource_read>> &server_catalog::reads_running() {
    return impl_->reads_running;
}

const std::vector<std::shared_ptr<resource_read>> &
server_catalog::reads_running() const {
    return impl_->reads_running;
}

std::mutex &server_catalog::local_publish_mutex() {
    return impl_->local_publish_mutex;
}

const std::mutex &server_catalog::local_publish_mutex() const {
    return impl_->local_publish_mutex;
}

std::deque<local_publish_result> &server_catalog::local_publish_done() {
    return impl_->local_publish_done;
}

const std::deque<local_publish_result> &
server_catalog::local_publish_done() const {
    return impl_->local_publish_done;
}
} // namespace manotete::game::net
