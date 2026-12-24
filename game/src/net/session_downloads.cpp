#include "manotete/game/net/session_downloads.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/bytes.h"
#include "manotete/engine/core/log.h"
#include "manotete/engine/core/sha256.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/data/library_index.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/resource_store.h"
#include "manotete/game/net/session.h"
#include "manotete/game/net/session_context.h"

namespace manotete::game::net {
struct session_downloads::impl {
    session *session_;

    explicit impl(session &owner) : session_(&owner) {}
};

session_downloads::session_downloads(session &owner)
    : impl_(std::make_unique<impl>(owner)) {}

session_downloads::~session_downloads() = default;

namespace {
/// A need that received nothing for this long is reported once, so a transfer
/// that never answers stays visible in the log without flooding it.
constexpr std::uint64_t download_stall_warn_ms = 5000;

/// A ResourceNeed is repeated this quickly while nothing comes back: the
/// server drops one it cannot start yet, and a single long timeout per
/// resource would stall the whole sync for seconds at a time.
constexpr std::uint64_t download_retry_ms = 300;

/// Whether a resource is needed before the player has picked a role.
/// @param entry Single element of the caller's collection, read only.
/// @return True when is preview resource holds; false otherwise.
} // namespace

[[nodiscard]] bool
session_downloads::is_preview_resource(const resource_entry &entry) const {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (entry.kind == static_cast<std::uint8_t>(resource_kind::MapThumbnail)) {
        return true;
    }

    if (entry.kind !=
        static_cast<std::uint8_t>(resource_kind::CharacterSprite)) {
        return false;
    }

    return std::ranges::any_of(
        ctx.role_catalog, [&entry](const playable_role &role) {
            return role.has_preview_hash &&
                   hash_equals(std::as_bytes(std::span(entry.hash)),
                               std::as_bytes(std::span(role.preview_hash)));
        });
}

[[nodiscard]] bool session_downloads::download_active() const {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (!ctx.pending_downloads.empty()) {
        return true;
    }

    return ctx.resources->first_downloading().has_value();
}

[[nodiscard]] std::optional<int>
session_downloads::active_download_index() const {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    const std::optional<std::size_t> index = ctx.resources->first_downloading();

    if (!index.has_value()) {
        return {};
    }

    return static_cast<int>(*index);
}

namespace {
/// Whether this content already waits for an answer, so the start pass never
/// asks for it twice.
/// @param hash Borrowed non-owning view of the caller's elements.
/// @return True when the operation succeeded; false on refusal or failure.
} // namespace

[[nodiscard]] bool
session_downloads::need_pending(engine::core::const_byte_span hash) const {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    return std::ranges::any_of(
        ctx.pending_downloads, [hash](const pending_download &pending) {
            return hash_equals(std::as_bytes(std::span(pending.hash)), hash);
        });
}

/// Drops needs that can no longer be answered: the resource left the catalog,
/// is already present, or its first chunk has arrived.
/// @throws std::bad_alloc when allocating state or buffers.
void session_downloads::prune_pending_downloads() {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    std::vector<pending_download> &pending = ctx.pending_downloads;

    for (std::size_t index = 0; index < pending.size();) {
        const std::optional<int> entry_index = ctx.resources->find_hash(
            std::as_bytes(std::span(pending.at(index).hash)));

        const resource_entry *entry =
            entry_index.has_value()
                ? ctx.resources->at(static_cast<std::size_t>(*entry_index))
                : nullptr;

        const bool answered = entry == nullptr || entry->available ||
                              (entry_index.has_value() &&
                               ctx.resources->downloading(*entry_index));

        if (answered) {
            pending.erase(pending.begin() + static_cast<long>(index));
            continue;
        }

        ++index;
    }
}

/// Repeats every need the server has not answered yet, and reports one that
/// stays unanswered past the stall interval exactly once, so a broken transfer
/// stays visible in the log without a line per retry.
/// @param now Current timestamp or tick used as the baseline.
/// @throws std::bad_alloc when logging allocates.
void session_downloads::retry_pending_downloads(std::uint64_t now) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    for (pending_download &pending : ctx.pending_downloads) {
        if (now - pending.requested_ticks < download_retry_ms) {
            continue;
        }

        message_resource_need need{};
        need.hash = pending.hash;
        session_.client_send(msg::ResourceNeed, &need, sizeof(need));
        pending.requested_ticks = now;

        if (pending.stall_warned ||
            now - pending.first_requested_ticks < download_stall_warn_ms) {
            continue;
        }

        pending.stall_warned = true;

        const std::optional<int> entry_index =
            ctx.resources->find_hash(std::as_bytes(std::span(pending.hash)));

        if (!entry_index.has_value()) {
            continue;
        }

        const resource_entry *entry =
            ctx.resources->at(static_cast<std::size_t>(*entry_index));

        if (entry != nullptr) {
            engine::core::log_warning(engine::i18n::key::logDownloadTimeout,
                                      entry->rel.c_str());
        }
    }
}

void session_downloads::resolve_library_entries() {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (ctx.library == nullptr) {
        return;
    }

    for (std::size_t index = 0; index < ctx.resources->entries().size();
         ++index) {
        resource_entry &entry = *ctx.resources->at(index);

        if (entry.available) {
            continue;
        }

        engine::core::sha256_digest digest;
        std::memcpy(digest.data(), entry.hash.data(), digest.size());

        // A catalog entry was only waiting for the index; a match now makes
        // the room read this machine's own file and skip the download.
        const std::string path = ctx.library->find(digest);

        if (!path.empty()) {
            ctx.resources->set_path(static_cast<int>(index), path);
        }
    }

    if (ctx.thumbnail_path.empty() && ctx.has_thumbnail_hash) {
        const std::optional<int> index = ctx.resources->find_hash(
            std::as_bytes(std::span(ctx.thumbnail_hash)));

        if (index.has_value()) {
            const resource_entry *entry =
                ctx.resources->at(static_cast<std::size_t>(*index));

            if (entry != nullptr && entry->available) {
                ctx.thumbnail_path = entry->path;
            }
        }
    }
}

void session_downloads::request_downloads(bool preview_only) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (!ctx.welcome_received || ctx.resources == nullptr) {
        return;
    }

    // Nothing may be downloaded before the library index is complete, or a
    // manual import and the download would race for the same resource.
    if (ctx.library == nullptr || !ctx.library->ready()) {
        return;
    }

    const auto now = static_cast<std::uint64_t>(SDL_GetTicks());

    session_.prune_pending_downloads();
    session_.retry_pending_downloads(now);

    std::size_t in_flight = ctx.pending_downloads.size();
    const std::size_t entries = ctx.resources->entries().size();

    // One pass both counts the running transfers and fills the free slots:
    // counting them separately scanned the whole catalog an extra time on
    // every loading frame.
    for (std::size_t index = 0; index < entries; ++index) {
        if (ctx.resources->downloading(static_cast<int>(index))) {
            ++in_flight;
            continue;
        }

        if (in_flight >= static_cast<std::size_t>(max_parallel_transfers)) {
            continue;
        }

        resource_entry &entry = *ctx.resources->at(index);

        // A resource the server does not hold yet can only be uploaded, so
        // asking for it would be ignored and waste a slot.
        if (entry.available || !entry.fetchable) {
            continue;
        }

        if (session_.need_pending(std::as_bytes(std::span(entry.hash)))) {
            continue;
        }

        // A running cache check may prove this file is already present, so
        // wait for its verdict instead of downloading a second copy.
        if (ctx.resources->cache_check_pending(
                std::as_bytes(std::span(entry.hash)), entry.rel)) {
            continue;
        }

        if (preview_only && !session_.is_preview_resource(entry)) {
            continue;
        }

        pending_download pending;
        std::memcpy(pending.hash.data(), entry.hash.data(), hash_size);
        pending.requested_ticks = now;
        pending.first_requested_ticks = now;
        ctx.pending_downloads.push_back(pending);

        message_resource_need need{};
        need.hash = entry.hash;
        session_.client_send(msg::ResourceNeed, &need, sizeof(need));

        ++in_flight;
    }
}

void session_downloads::report_catalog_state() {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (!ctx.catalog_complete || !ctx.client) {
        return;
    }

    const std::uint32_t missing = ctx.resources->missing_count();

    if (!ctx.catalog_state_dirty && missing == ctx.last_reported_missing) {
        return;
    }

    message_catalog_state state{};
    state.missing = missing;
    session_.client_send(msg::CatalogState, &state, sizeof(state));
    ctx.last_reported_missing = missing;
    ctx.catalog_state_dirty = false;
}
} // namespace manotete::game::net
