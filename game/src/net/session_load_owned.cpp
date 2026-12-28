#include "manotete/game/net/session_load_owned.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "manotete/game/assets/cache.h"
#include "manotete/game/net/session.h"
#include "manotete/game/net/session_context.h"
#include "manotete/game/net/wire_writer.h"

namespace manotete::game::net {
struct session_load_owned::impl {
    session *owner;
    explicit impl(session &session_ref) : owner(&session_ref) {}
};

session_load_owned::session_load_owned(session &owner)
    : impl_(std::make_unique<impl>(owner)) {}

session_load_owned::~session_load_owned() = default;

[[nodiscard]] owned_resource *
session_load_owned::owned_add(engine::core::const_byte_span hash,
                              std::string_view rel, std::string_view path,
                              resource_kind kind, std::uint32_t owner) {
    auto &session_ = *impl_->owner;
    auto &ctx = session_.context();

    const std::string key(rel);
    const auto recorded = ctx.owned_rel_rows.find(key);

    const auto rel_hit = [&path, &kind, &owner, &hash,
                          &ctx](std::size_t index, owned_resource &owned) {
        // A file offered again after its contents changed has to be served
        // under its new digest, or the upload request that arrives for the
        // new hash finds nothing here and the room waits forever.
        if (!hash_equals(std::as_bytes(std::span(owned.hash)), hash)) {
            wire_writer::store_hash(hash, owned.hash);
            owned.path.assign(path);
            ctx.owned_hash_rows.insert_or_assign(digest_key(hash), index);
        }

        owned.kind = static_cast<std::uint8_t>(kind);
        owned.owner = owner;

        return &owned;
    };

    if (recorded != ctx.owned_rel_rows.end() &&
        recorded->second < ctx.owned.size()) {
        owned_resource &owned = ctx.owned.at(recorded->second);

        if (owned.rel == rel) {
            return rel_hit(recorded->second, owned);
        }
    }

    for (std::size_t index = 0; index < ctx.owned.size(); ++index) {
        owned_resource &owned = ctx.owned.at(index);

        if (owned.rel == rel) {
            ctx.owned_rel_rows.insert_or_assign(key, index);
            return rel_hit(index, owned);
        }
    }

    owned_resource owned;
    wire_writer::store_hash(hash, owned.hash);
    owned.rel.assign(rel);
    owned.path.assign(path);
    owned.kind = static_cast<std::uint8_t>(kind);
    owned.owner = owner;
    ctx.owned.push_back(std::move(owned));

    const std::size_t row = ctx.owned.size() - 1;
    ctx.owned_rel_rows.insert_or_assign(key, row);
    ctx.owned_hash_rows.emplace(digest_key(hash), row);

    return &ctx.owned.back();
}

[[nodiscard]] const owned_resource *
session_load_owned::owned_find_hash(engine::core::const_byte_span hash) const {
    auto &session_ = *impl_->owner;
    auto &ctx = session_.context();

    const std::string key = digest_key(hash);

    const auto recorded = ctx.owned_hash_rows.find(key);

    if (recorded != ctx.owned_hash_rows.end() &&
        recorded->second < ctx.owned.size()) {
        const owned_resource &owned = ctx.owned.at(recorded->second);

        if (hash_equals(std::as_bytes(std::span(owned.hash)), hash)) {
            return &owned;
        }
    }

    for (std::size_t index = 0; index < ctx.owned.size(); ++index) {
        const owned_resource &owned = ctx.owned.at(index);

        if (hash_equals(std::as_bytes(std::span(owned.hash)), hash)) {
            ctx.owned_hash_rows.emplace(key, index);
            return &owned;
        }
    }

    return nullptr;
}

[[nodiscard]] const owned_resource *
session_load_owned::owned_find_rel(std::string_view rel) const {
    auto &session_ = *impl_->owner;
    auto &ctx = session_.context();

    const std::string key(rel);

    const auto recorded = ctx.owned_rel_rows.find(key);

    if (recorded != ctx.owned_rel_rows.end() &&
        recorded->second < ctx.owned.size()) {
        const owned_resource &owned = ctx.owned.at(recorded->second);

        if (owned.rel == rel) {
            return &owned;
        }
    }

    for (std::size_t index = 0; index < ctx.owned.size(); ++index) {
        const owned_resource &owned = ctx.owned.at(index);

        if (owned.rel == rel) {
            ctx.owned_rel_rows.insert_or_assign(key, index);
            return &owned;
        }
    }

    return nullptr;
}

void session_load_owned::release_character(session_player &player) {
    auto &session_ = *impl_->owner;
    auto &ctx = session_.context();

    if (!player.character.loaded) {
        return;
    }

    if (ctx.game->assets() != nullptr) {
        for (const session_expression &expression_data :
             player.character.expressions) {
            if (!expression_data.path.empty()) {
                ctx.game->assets()->drop(expression_data.path);
            }
        }
    }

    player.character = session_character{};
}
} // namespace manotete::game::net
