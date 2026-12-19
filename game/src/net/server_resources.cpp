#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <exception>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/core/bytes.h"
#include "manotete/engine/core/sha256.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/net/local_offer.h"
#include "manotete/game/net/protocol_wire.h"
#include "manotete/game/net/resource_store.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/server_internal.h"

namespace manotete::game::net {
std::string catalog_row_key(std::uint32_t owner, std::string_view rel) {
    std::string key;
    key.reserve(rel.size() + sizeof(owner));

    for (int shift = 24; shift >= 0; shift -= 8) {
        key.push_back(static_cast<char>(
            (owner >> static_cast<std::uint32_t>(shift)) & 0xFFU));
    }

    key.append(rel);
    return key;
}

const server_catalog_entry *catalog_find(const server_state &state,
                                         std::uint32_t owner,
                                         std::string_view rel) {
    const std::string key = catalog_row_key(owner, rel);

    const auto recorded = state.catalog_rows.find(key);

    if (recorded != state.catalog_rows.end() &&
        recorded->second < state.catalog.size()) {
        const server_catalog_entry &entry = state.catalog.at(recorded->second);

        if (entry.owner == owner && entry.rel == rel) {
            return &entry;
        }
    }

    for (std::size_t index = 0; index < state.catalog.size(); ++index) {
        const server_catalog_entry &entry = state.catalog.at(index);

        if (entry.owner == owner && entry.rel == rel) {
            state.catalog_rows.insert_or_assign(key, index);
            return &entry;
        }
    }

    return nullptr;
}

server_catalog_entry *catalog_find(server_state &state, std::uint32_t owner,
                                   std::string_view rel) {
    const std::string key = catalog_row_key(owner, rel);

    const auto recorded = state.catalog_rows.find(key);

    if (recorded != state.catalog_rows.end() &&
        recorded->second < state.catalog.size()) {
        server_catalog_entry &entry = state.catalog.at(recorded->second);

        if (entry.owner == owner && entry.rel == rel) {
            return &entry;
        }
    }

    for (std::size_t index = 0; index < state.catalog.size(); ++index) {
        server_catalog_entry &entry = state.catalog.at(index);

        if (entry.owner == owner && entry.rel == rel) {
            state.catalog_rows.insert_or_assign(key, index);
            return &entry;
        }
    }

    return nullptr;
}

void rebuild_rows(server_state &state) {
    state.catalog_rows.clear();
    state.resource_rows.clear();

    for (std::size_t index = 0; index < state.catalog.size(); ++index) {
        const server_catalog_entry &entry = state.catalog.at(index);

        state.catalog_rows.insert_or_assign(
            catalog_row_key(entry.owner, entry.rel), index);
    }

    for (std::size_t index = 0; index < state.resources.size(); ++index) {
        state.resource_rows.emplace(digest_key(std::as_bytes(std::span(
                                        state.resources.at(index).hash))),
                                    index);
    }
}

server_catalog_entry *
server_state::catalog_add(const message_upload_offer &offer) {
    const std::string_view rel = wire_text(offer.rel);

    if (rel.empty()) {
        return nullptr;
    }

    if (server_catalog_entry *existing =
            catalog_find(*this, offer.owner, rel)) {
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
    catalog.push_back(std::move(entry));

    catalog_rows.insert_or_assign(catalog_row_key(offer.owner, rel),
                                  catalog.size() - 1);

    return &catalog.back();
}

server_resource *
server_state::resource_find(engine::core::const_byte_span hash) {
    const std::string key = digest_key(hash);

    const auto recorded = resource_rows.find(key);

    if (recorded != resource_rows.end() &&
        recorded->second < resources.size()) {
        server_resource &resource = resources.at(recorded->second);

        if (hash_equals(std::as_bytes(std::span(resource.hash)), hash)) {
            return &resource;
        }
    }

    for (std::size_t index = 0; index < resources.size(); ++index) {
        server_resource &resource = resources.at(index);

        if (hash_equals(std::as_bytes(std::span(resource.hash)), hash)) {
            resource_rows.emplace(key, index);
            return &resource;
        }
    }

    return nullptr;
}

const server_resource *
server_state::resource_find(engine::core::const_byte_span hash) const {
    const std::string key = digest_key(hash);

    const auto recorded = resource_rows.find(key);

    if (recorded != resource_rows.end() &&
        recorded->second < resources.size()) {
        const server_resource &resource = resources.at(recorded->second);

        if (hash_equals(std::as_bytes(std::span(resource.hash)), hash)) {
            return &resource;
        }
    }

    for (std::size_t index = 0; index < resources.size(); ++index) {
        const server_resource &resource = resources.at(index);

        if (hash_equals(std::as_bytes(std::span(resource.hash)), hash)) {
            resource_rows.emplace(key, index);
            return &resource;
        }
    }

    return nullptr;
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

    const std::string path = owner->resources->cache_file(hash, resource.rel);

    if (owner->resources->cache_hit(hash, resource.rel, size)) {
        resource.available = true;
        resource.path = path;
    }

    resources.push_back(std::move(resource));

    resource_rows.emplace(digest_key(hash), resources.size() - 1);

    return &resources.back();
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

void broadcast_catalog_entries(server_state &state,
                               std::span<const message_catalog_entry> entries) {
    std::vector<std::uint8_t> packet;
    encode_catalog_batch(entries, packet);
    state.broadcast(msg::CatalogEntry, packet.data(), packet.size(), false);
}
} // namespace server_detail

void server_state::send_catalog(std::uint32_t peer_id) {
    // The rows go out in batches, so a joining peer's catalog burst is a
    // handful of reliable messages instead of one per file: a library of
    // thousands of rows used to queue thousands of packets behind the join.
    std::vector<message_catalog_entry> batch;

    batch.reserve(catalog_batch_limit);
    std::vector<std::uint8_t> packet;

    for (const server_catalog_entry &entry : catalog) {
        batch.push_back(server_detail::catalog_message(
            entry, resource_find(std::as_bytes(std::span(entry.hash)))));

        if (batch.size() < catalog_batch_limit) {
            continue;
        }

        packet.clear();
        encode_catalog_batch(batch, packet);
        send(peer_id, msg::CatalogEntry, packet.data(), packet.size());
        batch.clear();
    }

    if (!batch.empty()) {
        packet.clear();
        encode_catalog_batch(batch, packet);
        send(peer_id, msg::CatalogEntry, packet.data(), packet.size());
    }

    message_catalog_end end{};
    end.count = static_cast<std::uint32_t>(catalog.size());
    send(peer_id, msg::CatalogEnd, &end, sizeof(end));
}

namespace server_detail {
void handle_offer(server_state &state, server_peer &peer,
                  const message_upload_offer &offer) {
    if (!peer.hello || wire_text(offer.rel).empty()) {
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
        if (state.host_characters) {
            if (peer.id != state.owner->self_id) {
                return;
            }

            normalized.owner = 0;
        } else {
            normalized.owner = self_owner;
        }
    } else if (normalized.owner != 0) {
        return;
    }

    server_catalog_entry *entry = state.catalog_add(normalized);

    if (entry == nullptr) {
        return;
    }

    entry->provider = peer.id;

    state.resource_ensure(std::as_bytes(std::span(entry->hash)), entry->size,
                          entry->rel);

    if (peer.uploads_complete) {
        peer.uploads_complete = false;
    }

    const server_resource *resource =
        state.resource_find(std::as_bytes(std::span(entry->hash)));

    const message_catalog_entry message = catalog_message(*entry, resource);

    broadcast_catalog_entries(state, {&message, 1});
}
} // namespace server_detail

bool register_local_offer(session &session_data, server_state &state,
                          resource_kind kind, std::string_view rel,
                          std::string_view path, std::uint32_t size,
                          engine::core::const_byte_span digest, bool owned) {
    message_upload_offer offer{};
    hash_store(digest, offer.hash);
    offer.size = size;
    offer.owner = 0;
    offer.kind = static_cast<std::uint8_t>(kind);
    wire_copy(offer.rel, rel);

    server_catalog_entry *entry = state.catalog_add(offer);

    if (entry == nullptr) {
        return false;
    }

    entry->provider = 0;

    server_resource *resource = state.resource_ensure(
        std::as_bytes(std::span(entry->hash)), entry->size, entry->rel);

    if (resource == nullptr) {
        return false;
    }

    resource->available = true;
    resource->path.assign(path);

    if (owned) {
        owned_add(session_data, digest, rel, path, kind, 0);
    }

    const message_catalog_entry message =
        server_detail::catalog_message(*entry, resource);

    server_detail::broadcast_catalog_entries(state, {&message, 1});

    return true;
}

bool publish_local_file(session &session_data, server_state &state,
                        resource_kind kind, std::string_view rel, bool owned) {
    // The data library still names its files by owning string, so the view is
    // materialized for that call alone.
    const std::string rel_name{rel};

    const std::string path = session_data.game->data->path(rel_name);
    const std::optional<std::size_t> size = engine::platform::file::size(path);

    if (!size || *size == 0 ||
        static_cast<std::uint64_t>(*size) > max_offer_bytes) {
        return false;
    }

    engine::core::sha256_digest digest;

    try {
        digest = engine::core::sha256_file(path);
    } catch (const std::exception &) {
        return false;
    }

    return register_local_offer(session_data, state, kind, rel_name, path,
                                static_cast<std::uint32_t>(*size),
                                std::as_bytes(std::span(digest)), owned);
}
} // namespace manotete::game::net
