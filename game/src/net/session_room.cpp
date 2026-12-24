#include "manotete/game/net/session_room.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/net/resource_store.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/session.h"
#include "manotete/game/net/session_context.h"
#include "manotete/game/play/presentation.h"
#include "manotete/game/play/room_history_internal.h"
#include "manotete/game/recording/recorder.h"

namespace manotete::game::net {
struct session_room::impl {
    session *session_;

    explicit impl(session &owner) : session_(&owner) {}
};

session_room::session_room(session &owner)
    : impl_(std::make_unique<impl>(owner)) {}

session_room::~session_room() = default;

namespace {
/// A served room copies the whole catalog into its own resource store, and that
/// copy scans every entry, so it waits for a change or this interval instead of
/// running on every frame.
constexpr std::uint64_t catalog_mirror_interval_ms = 100;

/// The store row this catalog row already occupies, or nothing when the store
/// holds no exact copy of it. A recorded index is trusted only while the store
/// still holds exactly this owner, name, digest, length and kind, so a row
/// another pass shifted away is added again under its own name instead of
/// rewriting a neighbour.
/// @param entry Single element of the caller's collection, read only.
/// @param mirrored Borrowed non-owning view of the caller's elements.
/// @return The requested value, or nullopt when none is available.
} // namespace

[[nodiscard]] std::optional<int>
session_room::mirrored_index(const server_catalog_entry &entry,
                             std::span<const resource_entry> mirrored) const {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    const auto owners = ctx.mirror_index.find(entry.owner);

    if (owners == ctx.mirror_index.end()) {
        return {};
    }

    const auto recorded = owners->second.find(entry.rel);

    if (recorded == owners->second.end()) {
        return {};
    }

    const std::size_t index = recorded->second;

    if (index >= mirrored.size()) {
        return {};
    }

    const resource_entry &local = mirrored.subspan(index, 1).front();

    if (local.owner != entry.owner || local.rel != entry.rel ||
        local.size != entry.size || local.kind != entry.kind ||
        !hash_equals(std::as_bytes(std::span(local.hash)),
                     std::as_bytes(std::span(entry.hash)))) {
        return {};
    }

    return static_cast<int>(index);
}

void session_room::set_error(std::string_view key) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    engine::core::log_error(key);
    ctx.error = key;
    ctx.current_stage = stage::Closed;
}

[[nodiscard]] std::string_view session_room::error_text() const {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (ctx.error.empty()) {
        return {};
    }

    return engine::i18n::tr(ctx.error);
}

void session_room::apply_global_music(std::uint32_t index) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (ctx.room->global_music_index == index) {
        return;
    }

    ctx.room->global_music_index = index;

    if (ctx.game != nullptr && ctx.game->recordings().recorder() != nullptr) {
        ctx.game->recordings().recorder()->capture_music(index);
    }
}

void session_room::apply_room_state(const message_room_state &state) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    ctx.last_room_state = state;
    ctx.room_state_seen = true;
    session_.apply_global_music(state.global_music_index);

    std::vector<session_player> removed = play::room::apply_room_state(
        *ctx.room, state, ctx.current_stage == stage::Playing);

    for (session_player &player : removed) {
        session_.release_character(player);
    }

    ctx.voice_backend.tts_online = state.voice_online != 0;
    ctx.voice_backend.mt_online = state.mt_online != 0;
}

void session_room::serve_room() {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    server_state *state = ctx.server_state.get();

    if (state == nullptr) {
        return;
    }

    state->open_room();

    const message_room_state room = state->room_snapshot(session_);
    session_.apply_room_state(room);

    const auto now = static_cast<std::uint64_t>(SDL_GetTicks());

    if (state->catalog().size() == ctx.mirror_entries &&
        now - ctx.mirror_ticks < catalog_mirror_interval_ms) {
        return;
    }

    // A shorter catalog means an owner left, so its rows are gone from the
    // store and every later index shifted; dropping the record table keeps it
    // free of keys nothing can match again, and the next pass rebuilds what
    // the store still holds.
    if (state->catalog().size() < ctx.mirror_entries) {
        ctx.mirror_index.clear();
    }

    ctx.mirror_entries = state->catalog().size();
    ctx.mirror_ticks = now;

    for (const server_catalog_entry &entry : state->catalog()) {
        // Adding a row can extend the store, so the span is taken per row
        // rather than once before the loop.
        std::optional<int> index =
            session_.mirrored_index(entry, ctx.resources->entries());

        if (!index.has_value()) {
            index = ctx.resources->add(
                std::as_bytes(std::span(entry.hash)), entry.size,
                static_cast<resource_kind>(entry.kind), entry.owner, entry.rel);

            if (!index.has_value()) {
                continue;
            }

            ctx.mirror_index[entry.owner][entry.rel] =
                static_cast<std::size_t>(*index);
        }

        const server_resource *resource =
            state->resource_find(std::as_bytes(std::span(entry.hash)));

        if (resource != nullptr && resource->available) {
            ctx.resources->set_path(*index, resource->path);
        }
    }
}

void session_room::restore_history(const message_history_line *lines,
                                   std::size_t count) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();
    play::room::restore_history(*ctx.room, lines, count);
}

void session_room::handle_chat(const message_chat &chat) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    const std::string text =
        session_.repair_inbound_text(chat.speaker, wire_text(chat.text));

    play::room::handle_chat(*ctx.room, chat.speaker, text, chat.utterance,
                            chat.preset_voiced != 0);
}

[[nodiscard]] std::string
session_room::repair_inbound_text(std::uint32_t speaker,
                                  std::string_view text) const {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    const std::string clean = play::sanitize_room_text(text);

    if (std::string_view(clean) == text) {
        return clean;
    }

    if (speaker == 0) {
        engine::core::log_warning(engine::i18n::key::logBroadcastSanitized);
        return clean;
    }

    const play::player *source = ctx.room->player_by_id(speaker);
    std::string who = std::to_string(speaker);

    if (source != nullptr) {
        who = std::string(wire_text(source->info.nickname));
    }

    engine::core::log_warning(engine::i18n::key::logRoomTextSanitized, who);

    return clean;
}

void session_room::handle_chat_rejected(
    [[maybe_unused]] const message_chat_rejected &rejected) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    ctx.chat_pending = false;

    ctx.room->moderation_notice =
        engine::i18n::tr(engine::i18n::key::playModerationRejected);

    ctx.room->moderation_notice_ticks =
        static_cast<std::uint64_t>(SDL_GetTicks());
}

[[nodiscard]] std::uint32_t session_room::self_resource_owner() const {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    const session_player *self = ctx.room->self();

    if (self != nullptr && self->info.resource_owner != 0) {
        return self->info.resource_owner;
    }

    return ctx.room->self_id;
}

void session_room::refresh_role_previews() {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    for (playable_role &role : ctx.role_catalog) {
        if (!role.has_preview_hash || !role.preview.empty()) {
            continue;
        }

        const std::optional<int> index = ctx.resources->find_hash(
            std::as_bytes(std::span(role.preview_hash)));

        if (!index.has_value()) {
            continue;
        }

        const resource_entry *entry =
            ctx.resources->at(static_cast<std::size_t>(*index));

        if (entry != nullptr && entry->available) {
            role.preview = entry->path;
        }
    }
}
} // namespace manotete::game::net
