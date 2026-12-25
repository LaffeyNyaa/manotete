#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <deque>
#include <exception>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

#include "manotete/engine/core/bytes.h"
#include "manotete/engine/core/log.h"
#include "manotete/engine/core/sha256.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/item/item.h"
#include "manotete/game/net/local_offer.h"
#include "manotete/game/net/protocol_wire.h"
#include "manotete/game/net/resource_store.h"
#include "manotete/game/net/resource_store_state.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/server_internal.h"

namespace manotete::game::net {
namespace {
struct server_resources_io {
    template <typename state_type>
    static auto find_catalog(state_type &state, std::uint32_t owner,
                             std::string_view rel)
        -> std::conditional_t<std::is_const_v<state_type>,
                              const server_catalog_entry, server_catalog_entry>
            * {
        using entry_type = std::conditional_t<std::is_const_v<state_type>,
                                              const server_catalog_entry,
                                              server_catalog_entry>;

        const std::string key = rel_key(owner, rel);
        const auto recorded = state.catalog_rows().find(key);

        if (recorded != state.catalog_rows().end() &&
            recorded->second < state.catalog().size()) {
            entry_type &entry = state.catalog().at(recorded->second);

            if (entry.owner == owner && entry.rel == rel) {
                return &entry;
            }
        }

        for (std::size_t index = 0; index < state.catalog().size(); ++index) {
            entry_type &entry = state.catalog().at(index);

            if (entry.owner == owner && entry.rel == rel) {
                state.catalog_rows().insert_or_assign(key, index);
                return &entry;
            }
        }

        return nullptr;
    }

    template <typename resources_type>
    static auto
    find_resource(resources_type &resources,
                  std::unordered_map<std::string, std::size_t> &rows,
                  engine::core::const_byte_span hash)
        -> std::remove_reference_t<decltype(*resources.begin())> * {
        using resource_type =
            std::remove_reference_t<decltype(*resources.begin())>;

        const std::string key = digest_key(hash);
        const auto recorded = rows.find(key);

        if (recorded != rows.end() && recorded->second < resources.size()) {
            resource_type &resource = resources.at(recorded->second);

            if (hash_equals(std::as_bytes(std::span(resource.hash)), hash)) {
                return &resource;
            }
        }

        for (std::size_t index = 0; index < resources.size(); ++index) {
            resource_type &resource = resources.at(index);

            if (hash_equals(std::as_bytes(std::span(resource.hash)), hash)) {
                rows.emplace(key, index);
                return &resource;
            }
        }

        return nullptr;
    }
};
} // namespace

const server_catalog_entry *
server_state::catalog_find(std::uint32_t owner, std::string_view rel) const {
    return server_resources_io::find_catalog(*this, owner, rel);
}

server_catalog_entry *server_state::catalog_find(std::uint32_t owner,
                                                 std::string_view rel) {
    return server_resources_io::find_catalog(*this, owner, rel);
}

void server_state::rebuild_rows() {
    catalog_rows().clear();
    resource_rows().clear();

    for (std::size_t index = 0; index < catalog().size(); ++index) {
        const server_catalog_entry &entry = catalog().at(index);
        catalog_rows().insert_or_assign(rel_key(entry.owner, entry.rel), index);
    }

    for (std::size_t index = 0; index < resources().size(); ++index) {
        resource_rows().emplace(
            digest_key(std::as_bytes(std::span(resources().at(index).hash))),
            index);
    }
}

server_catalog_entry *
server_state::catalog_add(const message_upload_offer &offer) {
    const std::string_view rel = wire_text(offer.rel);

    if (rel.empty()) {
        return nullptr;
    }

    if (server_catalog_entry *existing = catalog_find(offer.owner, rel)) {
        existing->hash = offer.hash;
        existing->size = offer.size;
        existing->kind = offer.kind;
        return existing;
    }

    server_catalog_entry entry;
    entry.hash = offer.hash;
    entry.size = offer.size;
    entry.owner = offer.owner;
    entry.kind = offer.kind;
    entry.rel = std::string(rel);
    catalog().push_back(std::move(entry));

    catalog_rows().insert_or_assign(rel_key(offer.owner, rel),
                                    catalog().size() - 1);

    return &catalog().back();
}

server_resource *
server_state::resource_find(engine::core::const_byte_span hash) {
    return server_resources_io::find_resource(resources(), resource_rows(),
                                              hash);
}

const server_resource *
server_state::resource_find(engine::core::const_byte_span hash) const {
    return server_resources_io::find_resource(resources(), resource_rows(),
                                              hash);
}

server_resource *
server_state::resource_ensure(engine::core::const_byte_span hash,
                              std::uint32_t size, std::string_view rel) {
    if (server_resource *existing = resource_find(hash)) {
        return existing;
    }

    server_resource resource;
    hash_store(hash, resource.hash);
    resource.size = size;
    resource.rel = std::string(rel);

    const std::string path =
        owner()->context().resources->cache_file(hash, resource.rel);

    if (owner()->context().resources->cache_hit(hash, resource.rel, size)) {
        resource.available = true;
        resource.path = path;
    }

    resources().push_back(std::move(resource));

    resource_rows().emplace(digest_key(hash), resources().size() - 1);

    return &resources().back();
}

void server_state::announce_available(server_resource &resource) {
    if (resource.announced) {
        return;
    }

    resource.announced = true;

    message_resource_ready message{};
    message.hash = resource.hash;

    broadcast(msg::ResourceReady, &message, sizeof(message), false);
}

namespace server_detail {
message_catalog_entry catalog_message(const server_catalog_entry &entry,
                                      const server_resource *resource) {
    message_catalog_entry message{};
    message.hash = entry.hash;
    message.size = entry.size;
    message.owner = entry.owner;
    message.kind = entry.kind;
    message.available = resource != nullptr && resource->available ? 1 : 0;
    wire_copy(message.rel, entry.rel);

    return message;
}
} // namespace server_detail

void server_state::broadcast_catalog_entries(
    std::span<const message_catalog_entry> entries) {
    catalog_packet().clear();
    protocol_wire::encode_catalog_batch(entries, catalog_packet());

    broadcast(msg::CatalogEntry, catalog_packet().data(),
              catalog_packet().size(), false);
} // namespace server_detail

void server_state::send_catalog(std::uint32_t peer_id) {
    // The rows go out in batches, so a joining peer's catalog burst is a
    // handful of reliable messages instead of one per file: a library of
    // thousands of rows used to queue thousands of packets behind the join.
    // Both the batch rows and the encoded packet live on the room, so serving
    // a catalog allocates nothing per peer.
    std::size_t used = 0;
    std::uint32_t sent = 0;

    for (const server_catalog_entry &entry : catalog()) {
        // A room script's snapshot archive is the room's own input, never a
        // client resource; only the files prepared from it reach the catalog.
        if (entry.kind ==
            static_cast<std::uint8_t>(resource_kind::ScriptSnapshot)) {
            continue;
        }

        catalog_batch().at(used++) = server_detail::catalog_message(
            entry, resource_find(std::as_bytes(std::span(entry.hash))));

        ++sent;

        if (used < catalog_batch_limit) {
            continue;
        }

        catalog_packet().clear();

        protocol_wire::encode_catalog_batch(
            std::span(catalog_batch()).first(used), catalog_packet());

        send(peer_id, msg::CatalogEntry, catalog_packet().data(),
             catalog_packet().size());

        used = 0;
    }

    if (used != 0U) {
        catalog_packet().clear();

        protocol_wire::encode_catalog_batch(
            std::span(catalog_batch()).first(used), catalog_packet());

        send(peer_id, msg::CatalogEntry, catalog_packet().data(),
             catalog_packet().size());
    }

    message_catalog_end end{};
    end.count = sent;
    send(peer_id, msg::CatalogEnd, &end, sizeof(end));
}

namespace {
/// Offers one prepared item image into the room's catalog: the digest and size
/// must be sane, the rel must be the address the digest derives, and an
/// existing row for the same content must still agree with it.
/// @param room Serving room that takes the catalog row.
/// @param peer Uploading peer, whose id becomes the row's provider.
/// @param offer Borrowed upload offer; the caller keeps ownership.
/// @throws std::bad_alloc when the catalog row allocates.
void accept_item_image_offer(server_state &room, server_peer &peer,
                             const message_upload_offer &offer) {
    const bool nonzero_hash = std::ranges::any_of(
        offer.hash, [](std::uint8_t byte) { return byte != 0U; });

    if (offer.owner != 0 || !nonzero_hash || offer.size == 0U ||
        offer.size > item::item_image_limit) {
        return;
    }

    const std::string expected = item::image_rel(offer.hash);

    if (wire_text(offer.rel) != expected) {
        return;
    }

    if (const server_catalog_entry *existing = room.catalog_find(0, expected);
        existing != nullptr &&
        (existing->kind !=
             static_cast<std::uint8_t>(resource_kind::ItemImage) ||
         existing->size != offer.size ||
         !hash_equals(std::as_bytes(std::span(existing->hash)),
                      std::as_bytes(std::span(offer.hash))))) {
        return;
    }

    message_upload_offer normalized = offer;
    normalized.owner = 0;
    wire_copy(normalized.rel, expected);

    server_catalog_entry *entry = room.catalog_add(normalized);

    if (entry == nullptr) {
        return;
    }

    entry->provider = peer.id;

    room.resource_ensure(std::as_bytes(std::span(entry->hash)), entry->size,
                         entry->rel);

    if (peer.uploads_complete) {
        peer.uploads_complete = false;
    }

    const server_resource *resource =
        room.resource_find(std::as_bytes(std::span(entry->hash)));

    const message_catalog_entry message = catalog_message(*entry, resource);

    room.broadcast_catalog_entries({&message, 1});
}
} // namespace

void server_state::accept_snapshot_offer(server_peer &peer,
                                         const message_upload_offer &offer) {
    const std::string_view snapshot_rel = wire_text(offer.rel);

    if (!holds_slot(peer) || !peer.admin || offer.owner != 0 ||
        !script_snapshot_rel_valid(snapshot_rel)) {
        return;
    }

    if (const server_catalog_entry *existing = catalog_find(0, snapshot_rel);
        existing != nullptr &&
        (!hash_equals(std::as_bytes(std::span(existing->hash)),
                      std::as_bytes(std::span(offer.hash))) ||
         existing->size != offer.size)) {
        return;
    }

    server_catalog_entry *entry = catalog_add(offer);

    if (entry == nullptr) {
        return;
    }

    entry->provider = peer.id;

    resource_ensure(std::as_bytes(std::span(entry->hash)), entry->size,
                    entry->rel);

    if (peer.uploads_complete) {
        peer.uploads_complete = false;
    }
}

void server_state::handle_offer(server_peer &peer,
                                const message_upload_offer &offer) {
    if (!peer.hello || wire_text(offer.rel).empty()) {
        return;
    }

    if (offer.kind ==
        static_cast<std::uint8_t>(resource_kind::ScriptSnapshot)) {
        accept_snapshot_offer(peer, offer);
        return;
    }

    if (offer.kind == static_cast<std::uint8_t>(resource_kind::ItemImage)) {
        accept_item_image_offer(*this, peer, offer);
        return;
    }

    message_upload_offer normalized = offer;

    const std::uint32_t self_owner =
        peer.info.resource_owner != 0 ? peer.info.resource_owner : peer.id;

    const bool is_character =
        normalized.kind ==
            static_cast<std::uint8_t>(resource_kind::CharacterJson) ||
        normalized.kind ==
            static_cast<std::uint8_t>(resource_kind::CharacterSprite) ||
        normalized.kind ==
            static_cast<std::uint8_t>(resource_kind::CharacterVoice) ||
        normalized.kind ==
            static_cast<std::uint8_t>(resource_kind::CharacterPresetVoice);

    if (is_character) {
        if (room_host_roles()) {
            if (peer.id != owner()->room().self_id) {
                return;
            }

            normalized.owner = 0;
        } else {
            normalized.owner = self_owner;
        }
    } else if (normalized.owner != 0) {
        return;
    }

    server_catalog_entry *entry = catalog_add(normalized);

    if (entry == nullptr) {
        return;
    }

    entry->provider = peer.id;

    resource_ensure(std::as_bytes(std::span(entry->hash)), entry->size,
                    entry->rel);

    if (peer.uploads_complete) {
        peer.uploads_complete = false;
    }

    const server_resource *resource =
        resource_find(std::as_bytes(std::span(entry->hash)));

    const message_catalog_entry message = catalog_message(*entry, resource);

    broadcast_catalog_entries({&message, 1});
} // namespace server_detail

bool server_state::register_local_offer(
    session &session_data, resource_kind kind, std::string_view rel,
    std::string_view path, std::uint32_t size,
    engine::core::const_byte_span digest, bool owned) {
    message_upload_offer offer{};
    hash_store(digest, offer.hash);
    offer.size = size;
    offer.owner = 0;
    offer.kind = static_cast<std::uint8_t>(kind);
    wire_copy(offer.rel, rel);

    server_catalog_entry *entry = catalog_add(offer);

    if (entry == nullptr) {
        return false;
    }

    entry->provider = 0;

    server_resource *resource = resource_ensure(
        std::as_bytes(std::span(entry->hash)), entry->size, entry->rel);

    if (resource == nullptr) {
        return false;
    }

    resource->available = true;
    resource->path.assign(path);

    if (owned) {
        [[maybe_unused]] const owned_resource *added =
            session_data.owned_add(digest, rel, path, kind, 0);
    }

    const message_catalog_entry message =
        server_detail::catalog_message(*entry, resource);

    broadcast_catalog_entries({&message, 1});

    return true;
}

bool server_state::publish_local_file(session &session_data, resource_kind kind,
                                      std::string_view rel, bool owned) {
    // The data library still names its files by owning string, so the view is
    // materialized for that call alone.
    const std::string rel_name{rel};

    const std::string path =
        session_data.context().game->data()->path(rel_name);

    const std::optional<std::size_t> size =
        engine::platform::file::file_io::size(path);

    if (!size || *size == 0 ||
        static_cast<std::uint64_t>(*size) > max_offer_bytes) {
        return false;
    }

    auto result = std::make_shared<local_publish_result>();
    result->kind = kind;
    result->rel = rel_name;
    result->path = path;
    result->size = static_cast<std::uint32_t>(*size);
    result->owned = owned;

    server_state *room = &*this;

    // The digest is computed away from the frame loop, so publishing a whole
    // map or character never hashes its files on the serving thread; the
    // finished records are drained by `collect_local_publishes`.
    return session_data.context().hashes->submit({
        .work =
            [room, result] {
                try {
                    const std::optional<std::size_t> actual =
                        engine::platform::file::file_io::size(result->path);

                    if (actual.has_value() && *actual != 0 &&
                        static_cast<std::uint64_t>(*actual) <=
                            max_offer_bytes) {
                        const engine::core::sha256_digest digest =
                            engine::core::sha256::sha256_file(result->path);

                        std::memcpy(result->digest.data(), digest.data(),
                                    hash_size);

                        result->size = static_cast<std::uint32_t>(*actual);
                        result->ok = true;
                    }
                } catch (const std::exception &) {
                    result->ok = false;
                }

                try {
                    const std::scoped_lock lock(room->local_publish_mutex());
                    room->local_publish_done().push_back(std::move(*result));
                } catch (...) {
                    // A queue that cannot allocate cannot be signalled back,
                    // and letting this escape would terminate the worker.
                    [[maybe_unused]] const std::exception_ptr ignored =
                        std::current_exception();
                }
            },
        .discard = {},
    });
}

void server_state::collect_local_publishes() {
    std::deque<local_publish_result> done;

    {
        const std::scoped_lock lock(local_publish_mutex());
        done.swap(local_publish_done());
    }

    for (const local_publish_result &result : done) {
        if (!result.ok ||
            !register_local_offer(
                *owner(), result.kind, result.rel, result.path, result.size,
                std::as_bytes(std::span(result.digest)), result.owned)) {
            engine::core::log_warning(engine::i18n::key::logResourceUnsyncable,
                                      result.rel.c_str());
        }
    }
}
} // namespace manotete::game::net
