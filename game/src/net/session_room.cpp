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
#include "manotete/game/net/session_messages_internal.h"
#include "manotete/game/play/presentation.h"
#include "manotete/game/play/room_history_internal.h"
#include "manotete/game/recording/recorder.h"

namespace manotete::game::net {
namespace {
/** A served room copies the whole catalog into its own resource store, and that
    copy scans every entry, so it waits for a change or this interval instead of
    running on every frame. */
constexpr std::uint64_t catalog_mirror_interval_ms = 100;

/** The store row this catalog row already occupies, or nothing when the store
    holds no exact copy of it. A recorded index is trusted only while the store
    still holds exactly this owner, name, digest, length and kind, so a row
    another pass shifted away is added again under its own name instead of
    rewriting a neighbour. */
std::optional<int> mirrored_index(const session &session_data,
                                  const server_catalog_entry &entry,
                                  std::span<const resource_entry> mirrored) {
    const auto owners = session_data.mirror_index.find(entry.owner);

    if (owners == session_data.mirror_index.end()) {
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
} // namespace

void set_error(session &session_data, std::string_view key) {
    engine::core::log_error(key);
    session_data.error = key;
    session_data.current_stage = stage::Closed;
}

std::string_view session::error_text() const {
    if (error.empty()) {
        return {};
    }

    return engine::i18n::tr(error);
}

void apply_global_music(session &session_data, std::uint32_t index) {
    if (session_data.global_music_index == index) {
        return;
    }

    session_data.global_music_index = index;

    if (session_data.game != nullptr &&
        session_data.game->recorder != nullptr) {
        session_data.game->recorder->capture_music(index);
    }
}

void apply_room_state(session &session_data, const message_room_state &state) {
    session_data.last_room_state = state;
    session_data.room_state_seen = true;
    apply_global_music(session_data, state.global_music_index);

    std::vector<session_player> removed = play::apply_room_state(
        session_data, state, session_data.current_stage == stage::Playing);

    for (session_player &player : removed) {
        release_character(session_data, player);
    }

    session_data.voice_backend.tts_online = state.voice_online != 0;
    session_data.voice_backend.mt_online = state.mt_online != 0;
}

void serve_room(session &session_data) {
    server_state *state = session_data.server_state.get();

    if (state == nullptr) {
        return;
    }

    open_room(*state);

    const message_room_state room = room_snapshot(session_data, *state);
    apply_room_state(session_data, room);

    const auto now = static_cast<std::uint64_t>(SDL_GetTicks());

    if (state->catalog.size() == session_data.mirror_entries &&
        now - session_data.mirror_ticks < catalog_mirror_interval_ms) {
        return;
    }

    /** A shorter catalog means an owner left, so its rows are gone from the
        store and every later index shifted; dropping the record table keeps it
        free of keys nothing can match again, and the next pass rebuilds what
       the store still holds. */
    if (state->catalog.size() < session_data.mirror_entries) {
        session_data.mirror_index.clear();
    }

    session_data.mirror_entries = state->catalog.size();
    session_data.mirror_ticks = now;

    for (const server_catalog_entry &entry : state->catalog) {
        /** Adding a row can extend the store, so the span is taken per row
            rather than once before the loop. */
        std::optional<int> index = mirrored_index(
            session_data, entry, session_data.resources->entries());

        if (!index.has_value()) {
            index = session_data.resources->add(
                std::as_bytes(std::span(entry.hash)), entry.size,
                static_cast<resource_kind>(entry.kind), entry.owner, entry.rel);

            if (!index.has_value()) {
                continue;
            }

            session_data.mirror_index[entry.owner][entry.rel] =
                static_cast<std::size_t>(*index);
        }

        const server_resource *resource =
            state->resource_find(std::as_bytes(std::span(entry.hash)));

        if (resource != nullptr && resource->available) {
            session_data.resources->set_path(*index, resource->path);
        }
    }
}

void restore_history(session &session_data, const message_history_line *lines,
                     std::size_t count) {
    play::restore_history(session_data, lines, count);
}

void handle_chat(session &session_data, const message_chat &chat) {
    const std::string text =
        repair_inbound_text(session_data, chat.speaker, wire_text(chat.text));

    play::handle_chat(session_data, chat.speaker, text, chat.utterance,
                      chat.preset_voiced != 0);
}

std::string repair_inbound_text(const session &session_data,
                                std::uint32_t speaker, std::string_view text) {
    const std::string clean = play::sanitize_room_text(text);

    if (std::string_view(clean) == text) {
        return clean;
    }

    if (speaker == 0) {
        engine::core::log_warning(engine::i18n::key::logBroadcastSanitized);
        return clean;
    }

    const play::player *source = session_data.player_by_id(speaker);
    std::string who = std::to_string(speaker);

    if (source != nullptr) {
        who = std::string(wire_text(source->info.nickname));
    }

    engine::core::log_warning(engine::i18n::key::logRoomTextSanitized, who);

    return clean;
}

void handle_chat_rejected(
    session &session_data,
    [[maybe_unused]] const message_chat_rejected &rejected) {
    session_data.chat_pending = false;

    session_data.moderation_notice =
        engine::i18n::tr(engine::i18n::key::playModerationRejected);

    session_data.moderation_notice_ticks =
        static_cast<std::uint64_t>(SDL_GetTicks());
}

std::uint32_t self_resource_owner(const session &session_data) {
    const session_player *self = session_data.self();

    if (self != nullptr && self->info.resource_owner != 0) {
        return self->info.resource_owner;
    }

    return session_data.self_id;
}

void refresh_role_previews(session &session_data) {
    for (playable_role &role : session_data.role_catalog) {
        if (!role.has_preview_hash || !role.preview.empty()) {
            continue;
        }

        const std::optional<int> index = session_data.resources->find_hash(
            std::as_bytes(std::span(role.preview_hash)));

        if (!index.has_value()) {
            continue;
        }

        const resource_entry *entry =
            session_data.resources->at(static_cast<std::size_t>(*index));

        if (entry != nullptr && entry->available) {
            role.preview = entry->path;
        }
    }
}
} // namespace manotete::game::net
