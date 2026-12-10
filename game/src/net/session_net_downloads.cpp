#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/sha256.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/data/library_index.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/resource_store.h"
#include "manotete/game/net/session.h"

namespace manotete::game::net {
namespace {

/** A need that received nothing for this long is reported once, so a transfer
    that never answers stays visible in the log without flooding it. */
constexpr std::uint64_t download_stall_warn_ms = 5000;

/** A ResourceNeed is repeated this quickly while nothing comes back: the
    server drops one it cannot start yet, and a single long timeout per
    resource would stall the whole sync for seconds at a time. */
constexpr std::uint64_t download_retry_ms = 300;

/** Whether a resource is needed before the player has picked a role. */
bool is_preview_resource(const session &session_data,
                         const resource_entry &entry) {
    if (entry.kind == static_cast<std::uint8_t>(resource_kind::MapThumbnail)) {
        return true;
    }

    if (entry.kind !=
        static_cast<std::uint8_t>(resource_kind::CharacterSprite)) {
        return false;
    }

    return std::ranges::any_of(
        session_data.role_catalog, [&entry](const playable_role &role) {
            return role.has_preview_hash &&
                   hash_equals(entry.hash.data(), role.preview_hash.data());
        });
}

} // namespace

bool download_active(const session &session_data) {
    if (!session_data.pending_downloads.empty()) {
        return true;
    }

    for (std::size_t index = 0;
         index < session_data.resources->entries().size(); ++index) {
        if (session_data.resources->downloading(static_cast<int>(index))) {
            return true;
        }
    }

    return false;
}

int active_download_index(const session &session_data) {
    for (std::size_t index = 0;
         index < session_data.resources->entries().size(); ++index) {
        if (session_data.resources->downloading(static_cast<int>(index))) {
            return static_cast<int>(index);
        }
    }

    return -1;
}

namespace {

/** Whether this content already waits for an answer, so the start pass never
    asks for it twice. */
bool need_pending(const session &session_data,
                  const std::uint8_t hash[hash_size]) {
    return std::ranges::any_of(session_data.pending_downloads,
                               [hash](const pending_download &pending) {
                                   return hash_equals(pending.hash.data(),
                                                      hash);
                               });
}

/** Drops needs that can no longer be answered: the resource left the catalog,
    is already present, or its first chunk has arrived. */
void prune_pending_downloads(session &session_data) {
    std::vector<pending_download> &pending = session_data.pending_downloads;

    for (std::size_t index = 0; index < pending.size();) {
        const int entry_index =
            session_data.resources->find_hash(pending[index].hash.data());

        const resource_entry *entry =
            entry_index >= 0 ? session_data.resources->at(
                                   static_cast<std::size_t>(entry_index))
                             : nullptr;

        const bool answered = entry == nullptr || entry->available ||
                              session_data.resources->downloading(entry_index);

        if (answered) {
            pending.erase(pending.begin() + static_cast<long>(index));
            continue;
        }

        ++index;
    }
}

/** Repeats every need the server has not answered yet, and reports one that
    stays unanswered past the stall interval exactly once, so a broken transfer
    stays visible in the log without a line per retry. */
void retry_pending_downloads(session &session_data, std::uint64_t now) {
    for (pending_download &pending : session_data.pending_downloads) {
        if (now - pending.requested_ticks < download_retry_ms) {
            continue;
        }

        message_resource_need need;
        std::memcpy(need.hash, pending.hash.data(), hash_size);
        client_send(session_data, msg::ResourceNeed, &need, sizeof(need));
        pending.requested_ticks = now;

        if (pending.stall_warned ||
            now - pending.first_requested_ticks < download_stall_warn_ms) {
            continue;
        }

        pending.stall_warned = true;

        const int entry_index =
            session_data.resources->find_hash(pending.hash.data());

        if (entry_index < 0) {
            continue;
        }

        const resource_entry *entry =
            session_data.resources->at(static_cast<std::size_t>(entry_index));

        if (entry != nullptr) {
            engine::core::log_warning(engine::i18n::key::logDownloadTimeout,
                                      entry->rel.c_str());
        }
    }
}

} // namespace

void resolve_library_entries(session &session_data) {
    if (session_data.library == nullptr) {
        return;
    }

    for (std::size_t index = 0;
         index < session_data.resources->entries().size(); ++index) {
        resource_entry &entry = *session_data.resources->at(index);

        if (entry.available) {
            continue;
        }

        engine::core::sha256_digest digest;
        std::memcpy(digest.data(), entry.hash.data(), digest.size());

        /** A catalog entry was only waiting for the index; a match now makes
            the room read this machine's own file and skip the download. */
        const std::string path = session_data.library->find(digest);

        if (!path.empty()) {
            session_data.resources->set_path(static_cast<int>(index), path);
        }
    }

    if (session_data.thumbnail_path.empty() &&
        session_data.has_thumbnail_hash) {
        const int index = session_data.resources->find_hash(
            session_data.thumbnail_hash.data());

        if (index >= 0) {
            const resource_entry *entry =
                session_data.resources->at(static_cast<std::size_t>(index));

            if (entry != nullptr && entry->available) {
                session_data.thumbnail_path = entry->path;
            }
        }
    }
}

void request_downloads(session &session_data, bool preview_only) {
    if (!session_data.welcome_received || session_data.resources == nullptr) {
        return;
    }

    /** Nothing may be downloaded before the library index is complete, or a
        manual import and the download would race for the same resource. */
    if (session_data.library == nullptr || !session_data.library->ready()) {
        return;
    }

    const std::uint64_t now = static_cast<std::uint64_t>(SDL_GetTicks());

    prune_pending_downloads(session_data);
    retry_pending_downloads(session_data, now);

    std::size_t in_flight = session_data.pending_downloads.size();

    for (std::size_t index = 0;
         index < session_data.resources->entries().size(); ++index) {
        if (session_data.resources->downloading(static_cast<int>(index))) {
            ++in_flight;
        }
    }

    for (std::size_t index = 0;
         index < session_data.resources->entries().size() &&
         in_flight < static_cast<std::size_t>(max_parallel_transfers);
         ++index) {
        resource_entry &entry = *session_data.resources->at(index);

        /** A resource the server does not hold yet can only be uploaded, so
            asking for it would be ignored and waste a slot. */
        if (entry.available || !entry.fetchable ||
            session_data.resources->downloading(static_cast<int>(index))) {
            continue;
        }

        if (need_pending(session_data, entry.hash.data())) {
            continue;
        }

        /** A running cache check may prove this file is already present, so
            wait for its verdict instead of downloading a second copy. */
        if (session_data.resources->cache_check_pending(entry.hash.data(),
                                                        entry.rel)) {
            continue;
        }

        if (preview_only && !is_preview_resource(session_data, entry)) {
            continue;
        }

        pending_download pending;
        std::memcpy(pending.hash.data(), entry.hash.data(), hash_size);
        pending.requested_ticks = now;
        pending.first_requested_ticks = now;
        session_data.pending_downloads.push_back(pending);

        message_resource_need need;
        std::memcpy(need.hash, entry.hash.data(), hash_size);
        client_send(session_data, msg::ResourceNeed, &need, sizeof(need));

        ++in_flight;
    }
}

void report_catalog_state(session &session_data) {
    if (!session_data.catalog_complete || !session_data.client) {
        return;
    }

    const std::uint32_t missing = session_data.resources->missing_count();

    if (missing == session_data.last_reported_missing) {
        return;
    }

    message_catalog_state state;
    state.missing = missing;
    client_send(session_data, msg::CatalogState, &state, sizeof(state));
    session_data.last_reported_missing = missing;
}

} // namespace manotete::game::net
