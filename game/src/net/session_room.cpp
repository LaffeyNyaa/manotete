#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/net/resource_store.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/session.h"
#include "manotete/game/play/presentation.h"
#include "manotete/game/recording/recorder.h"

namespace manotete::game::net {
namespace {

/** A served room copies the whole catalog into its own resource store, and that
    copy scans every entry, so it waits for a change or this interval instead of
    running on every frame. */
constexpr std::uint64_t catalog_mirror_interval_ms = 100;

} // namespace

void set_error(session &session_data, std::string_view key) {
    engine::core::log_error(key);
    session_data.error = key;
    session_data.current_stage = stage::Closed;
}

const char *session::error_text() const {
    if (error.empty()) {
        return "";
    }

    return engine::i18n::tr(error).data();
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

    const std::uint64_t now = static_cast<std::uint64_t>(SDL_GetTicks());

    if (state->catalog.size() == session_data.mirror_entries &&
        now - session_data.mirror_ticks < catalog_mirror_interval_ms) {
        return;
    }

    session_data.mirror_entries = state->catalog.size();
    session_data.mirror_ticks = now;

    for (const server_catalog_entry &entry : state->catalog) {
        const int index = session_data.resources->add(
            entry.hash.data(), entry.size, entry.owner, entry.kind, entry.rel);

        if (index < 0) {
            continue;
        }

        const server_resource *resource =
            state->resource_find(entry.hash.data());

        if (resource != nullptr && resource->available) {
            session_data.resources->set_path(index, resource->path);
        }
    }
}

void restore_history(session &session_data, const message_history_line *lines,
                     std::size_t count) {
    play::restore_history(session_data, lines, count);
}

void handle_chat(session &session_data, const message_chat &chat) {
    play::handle_chat(session_data, chat.speaker,
                      wire_text(chat.text, chat_capacity), chat.utterance,
                      chat.preset_voiced != 0);
}

void handle_chat_rejected(session &session_data,
                          const message_chat_rejected &) {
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

        const int index =
            session_data.resources->find_hash(role.preview_hash.data());

        if (index < 0) {
            continue;
        }

        const resource_entry *entry =
            session_data.resources->at(static_cast<std::size_t>(index));

        if (entry != nullptr && entry->available) {
            role.preview = entry->path;
        }
    }
}

} // namespace manotete::game::net
