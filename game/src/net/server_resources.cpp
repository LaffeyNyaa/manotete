#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <exception>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/core/sha256.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/net/local_offer.h"
#include "manotete/game/net/resource_store.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/server_internal.h"

namespace manotete::game::net {

server_catalog_entry *
server_state::catalog_add(const message_upload_offer &offer) {
    const std::string_view rel = wire_text(offer.rel, rel_capacity);

    if (rel.empty()) {
        return nullptr;
    }

    for (server_catalog_entry &entry : catalog) {
        if (entry.owner == offer.owner && entry.rel == rel) {
            std::memcpy(entry.hash.data(), offer.hash, hash_size);
            entry.size = offer.size;
            entry.kind = offer.kind;
            return &entry;
        }
    }

    server_catalog_entry entry;
    std::memcpy(entry.hash.data(), offer.hash, hash_size);
    entry.size = offer.size;
    entry.owner = offer.owner;
    entry.kind = offer.kind;
    entry.rel = std::string(rel);
    catalog.push_back(std::move(entry));
    return &catalog.back();
}

server_resource *
server_state::resource_find(const std::uint8_t hash[hash_size]) {
    for (server_resource &resource : resources) {
        if (hash_equals(resource.hash.data(), hash)) {
            return &resource;
        }
    }

    return nullptr;
}

const server_resource *
server_state::resource_find(const std::uint8_t hash[hash_size]) const {
    for (const server_resource &resource : resources) {
        if (hash_equals(resource.hash.data(), hash)) {
            return &resource;
        }
    }

    return nullptr;
}

server_resource *
server_state::resource_ensure(const std::uint8_t hash[hash_size],
                              std::uint32_t size, std::string_view rel) {
    if (server_resource *existing = resource_find(hash)) {
        return existing;
    }

    server_resource resource;
    std::memcpy(resource.hash.data(), hash, hash_size);
    resource.size = size;
    resource.rel = std::string(rel);

    const std::string path = owner->resources->cache_file(hash, resource.rel);

    if (owner->resources->cache_hit(hash, resource.rel, size)) {
        resource.available = true;
        resource.path = path;
    }

    resources.push_back(std::move(resource));
    return &resources.back();
}

void server_state::announce_available(server_resource &resource) {
    if (resource.announced) {
        return;
    }

    resource.announced = true;

    message_resource_ready message{};
    std::memcpy(message.hash, resource.hash.data(), hash_size);

    broadcast(msg::ResourceReady, &message, sizeof(message), false);
}

void server_state::send_catalog(std::uint32_t peer_id) {
    for (const server_catalog_entry &entry : catalog) {
        const server_resource *resource = resource_find(entry.hash.data());

        message_catalog_entry message{};
        std::memcpy(message.hash, entry.hash.data(), hash_size);
        message.size = entry.size;
        message.owner = entry.owner;
        message.kind = entry.kind;

        message.available = resource != nullptr && resource->available ? 1 : 0;

        wire_copy(message.rel, sizeof(message.rel), entry.rel);
        send(peer_id, msg::CatalogEntry, &message, sizeof(message));
    }

    message_catalog_end end{};
    end.count = static_cast<std::uint32_t>(catalog.size());
    send(peer_id, msg::CatalogEnd, &end, sizeof(end));
}

namespace server_detail {

void handle_offer(server_state &state, server_peer &peer,
                  const message_upload_offer &offer) {
    if (!peer.hello || wire_text(offer.rel, sizeof(offer.rel)).empty()) {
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

    state.resource_ensure(entry->hash.data(), entry->size, entry->rel);

    if (peer.uploads_complete) {
        peer.uploads_complete = false;
    }

    const server_resource *resource = state.resource_find(entry->hash.data());

    message_catalog_entry message{};
    std::memcpy(message.hash, entry->hash.data(), hash_size);
    message.size = entry->size;
    message.owner = entry->owner;
    message.kind = entry->kind;
    message.available = resource != nullptr && resource->available ? 1 : 0;
    wire_copy(message.rel, sizeof(message.rel), entry->rel);
    state.broadcast(msg::CatalogEntry, &message, sizeof(message), false);
}

} // namespace server_detail

bool register_local_offer(session &session_data, server_state &state,
                          resource_kind kind, const std::string &rel,
                          const std::string &path, std::uint32_t size,
                          const std::array<std::uint8_t, hash_size> &digest,
                          bool owned) {
    message_upload_offer offer{};
    std::copy(digest.begin(), digest.end(), offer.hash);
    offer.size = size;
    offer.owner = 0;
    offer.kind = static_cast<std::uint8_t>(kind);
    wire_copy(offer.rel, sizeof(offer.rel), rel);

    server_catalog_entry *entry = state.catalog_add(offer);

    if (entry == nullptr) {
        return false;
    }

    entry->provider = 0;

    server_resource *resource =
        state.resource_ensure(entry->hash.data(), entry->size, entry->rel);

    if (resource == nullptr) {
        return false;
    }

    resource->available = true;
    resource->path = path;

    if (owned) {
        owned_add(session_data, digest.data(), rel.c_str(), path.c_str(),
                  static_cast<std::uint8_t>(kind), 0);
    }

    message_catalog_entry message{};
    std::memcpy(message.hash, entry->hash.data(), hash_size);
    message.size = entry->size;
    message.owner = entry->owner;
    message.kind = entry->kind;
    message.available = resource->available ? 1 : 0;
    wire_copy(message.rel, sizeof(message.rel), entry->rel);
    state.broadcast(msg::CatalogEntry, &message, sizeof(message), false);

    return true;
}

bool publish_local_file(session &session_data, server_state &state,
                        resource_kind kind, const std::string &rel,
                        bool owned) {
    const std::string path = session_data.game->data->path(rel);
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

    return register_local_offer(session_data, state, kind, rel, path,
                                static_cast<std::uint32_t>(*size), digest,
                                owned);
}

} // namespace manotete::game::net
