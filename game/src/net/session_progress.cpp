#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include <SDL3/SDL.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/assets/voice.h"
#include "manotete/game/net/resource_store.h"
#include "manotete/game/net/session.h"
#include "manotete/game/net/voice_prep.h"
#include "manotete/game/text/utf8.h"

namespace manotete::game::net {
namespace {
constexpr std::uint64_t sync_speed_window_ms = 1000;

/** Copies a formatted line into a caller-owned fixed detail buffer, truncating
    exactly the way the loading screen's text fields expect. */
void store_line(char *detail, std::size_t capacity, std::string_view value) {
    if (detail == nullptr || capacity == 0) {
        return;
    }

    /** The detail line carries names the room or another machine supplied, so a
        truncation steps back off a split sequence instead of handing the
       loading screen a dangling lead byte. */
    const std::size_t length = text::utf8_prefix_length(value, capacity - 1);

    const std::span<char> out{detail, capacity};

    std::ranges::copy_n(value.begin(), static_cast<std::ptrdiff_t>(length),
                        out.begin());

    out.subspan(length, 1).front() = '\0';
}

/** The loading title for one explicit wait reason. */
std::string_view wait_title(accept_wait reason) {
    switch (reason) {
    case accept_wait::Ready:
        return engine::i18n::key::netWaitReady;

    case accept_wait::Resources:
        return engine::i18n::key::netWaitResources;

    case accept_wait::Uploads:
        return engine::i18n::key::netWaitUploads;

    case accept_wait::VoiceRole:
        return engine::i18n::key::netWaitVoiceRole;

    default:
        return engine::i18n::key::netEnteringRoom;
    }
}

void wait_detail(session &session_data, char *detail, std::size_t capacity) {
    if (session_data.wait_player != session_data.self_id) {
        session_player *player =
            session_data.player_by_id(session_data.wait_player);

        if (player != nullptr) {
            const std::string name{wire_text(player->info.nickname)};

            if (!name.empty()) {
                store_line(detail, capacity,
                           engine::i18n::format(
                               engine::i18n::key::netWaitPlayer, name));

                return;
            }
        }
    }

    if (session_data.wait_reason == accept_wait::Resources &&
        session_data.wait_missing > 0) {
        store_line(detail, capacity,
                   engine::i18n::format(engine::i18n::key::netWaitMissing,
                                        session_data.wait_missing));
    }
}

/** The host clones the voices of the roles it supplies, and a joining client
    prepares the ones it plays; both show the same counts. */
void voice_progress_text(const voice_prep_state &prep, std::string_view &title,
                         char *detail, std::size_t capacity) {
    title = engine::i18n::key::loadingVoiceClone;

    store_line(detail, capacity,
               engine::i18n::format(engine::i18n::key::loadingVoiceCloneDetail,
                                    prep.done, prep.total));
}

/** Whether a resource transfer is still running, so the wait screen keeps
    showing the sync line while the player waits for others. */
bool sync_transfer_active(const session &session_data) {
    return download_active(session_data) || !session_data.upload_data.empty();
}

/** The asset label the sync line names, matching the Sync phase wording. */
std::string_view sync_asset_label(const session &session_data) {
    const std::optional<int> index = active_download_index(session_data);

    if (index.has_value()) {
        const resource_entry *entry =
            session_data.resources->at(static_cast<std::size_t>(*index));

        if (entry != nullptr) {
            const bool character =
                entry->kind ==
                    static_cast<std::uint8_t>(resource_kind::CharacterJson) ||
                entry->kind ==
                    static_cast<std::uint8_t>(resource_kind::CharacterSprite) ||
                entry->kind ==
                    static_cast<std::uint8_t>(resource_kind::CharacterVoice) ||
                entry->kind == static_cast<std::uint8_t>(
                                   resource_kind::CharacterPresetVoice);

            return character ? engine::i18n::key::netSyncCharacterAssets
                             : engine::i18n::key::netSyncMapAssets;
        }
    }

    return engine::i18n::key::loadingSyncResources;
}

/** Fills the localized speed + MB/MB line for an active download, or for the
    upload of the file currently being sent when nothing is coming down. */
void format_sync_stats(const session &session_data, char *detail,
                       std::size_t capacity) {
    std::uint64_t available = 0;
    std::uint64_t total = 0;

    if (download_active(session_data)) {
        available = session_data.resources->received_bytes();
        total = session_data.resources->total_bytes();
    } else {
        available = SDL_min(
            static_cast<std::uint64_t>(session_data.upload_index) * chunk_size,
            static_cast<std::uint64_t>(session_data.upload_data.size()));

        total = session_data.upload_data.size();
    }

    const std::string label(engine::i18n::tr(sync_asset_label(session_data)));

    store_line(
        detail, capacity,
        engine::i18n::format(
            engine::i18n::key::netSyncStats, label,
            static_cast<double>(session_data.sync_speed),
            static_cast<double>(static_cast<float>(available) / 1048576.0f),
            static_cast<double>(static_cast<float>(total) / 1048576.0f)));
}

/** The load-phase bar: near-done once textures still upload, else the share
    of the per-player load tasks this machine has run. */
float load_phase_target(std::uint32_t pending, const session &session_data) {
    if (pending > 0) {
        return 0.97f;
    }

    const float fraction = session_data.load_tasks > 0
                               ? static_cast<float>(session_data.load_task) /
                                     static_cast<float>(session_data.load_tasks)
                               : 1.0f;

    return 0.78f + (0.20f * fraction);
}

std::string_view load_phase_key(std::uint32_t pending,
                                const session &session_data) {
    if (pending > 0) {
        return engine::i18n::key::netUploadingTextures;
    }

    if (session_data.load_task == 0) {
        return engine::i18n::key::netReadingMaps;
    }

    return engine::i18n::key::netReadingCharacters;
}

/** The held-before-the-door display: entering, or the reason the host keeps
    this machine waiting, plus live sync stats while bytes still move. */
void wait_progress(session &session_data, std::string_view &title, char *detail,
                   std::size_t capacity) {
    const bool entering = !session_data.wait_status_received ||
                          session_data.wait_reason == accept_wait::None ||
                          (session_data.wait_reason == accept_wait::Ready &&
                           session_data.wait_player == session_data.self_id);

    if (entering) {
        title = engine::i18n::key::netEnteringRoom;
    } else {
        title = wait_title(session_data.wait_reason);
        wait_detail(session_data, detail, capacity);
    }

    if (!sync_transfer_active(session_data)) {
        return;
    }

    std::array<char, reason_capacity * 2> sync_detail{};

    format_sync_stats(session_data, sync_detail.data(), sync_detail.size());

    session_data.loading_sync_detail = sync_detail.data();
}

/** Voice trouble never stops the loading bar, but the screen must say the
    room now runs without it. */
void note_voice_failure(session &session_data) {
    const bool in_voice_phase =
        session_data.loading_step == loading_phase::VoiceClone ||
        (session_data.loading_step == loading_phase::StartServer &&
         session_data.boot == boot_step::VoiceClone);

    if (!in_voice_phase || session_data.voice == nullptr ||
        session_data.voice->failure_count() == 0) {
        return;
    }

    const auto failures =
        static_cast<unsigned long long>(session_data.voice->failure_count());

    const std::string reason = session_data.voice->failure();

    if (reason.empty()) {
        session_data.loading_error = engine::i18n::format(
            engine::i18n::key::loadingVoiceFailed, failures);

        return;
    }

    session_data.loading_error = engine::i18n::format(
        engine::i18n::key::loadingVoiceFailedReason, failures, reason.c_str());
}
} // namespace

void update_progress(session &session_data) {
    session_data.loading_sync_detail.clear();

    float target = 0.0f;
    std::string_view title = engine::i18n::key::loadingTitle;
    std::array<char, reason_capacity * 2> detail{};

    switch (session_data.loading_step) {
    case loading_phase::StartServer: {
        target = boot_progress(session_data);

        if (session_data.boot == boot_step::VoiceClone) {
            const voice_prep_state prep = voice_prep_progress(session_data);
            voice_progress_text(prep, title, detail.data(), detail.size());
            break;
        }

        title = engine::i18n::key::loadingStartServer;

        const std::string text(engine::i18n::tr(boot_detail_key(session_data)));

        SDL_strlcpy(detail.data(), text.c_str(), detail.size());

        break;
    }

    case loading_phase::Sync: {
        const std::uint64_t total = session_data.resources->total_bytes();

        const std::uint64_t available =
            session_data.resources->received_bytes();

        const float fraction =
            total > 0 ? static_cast<float>(static_cast<double>(available) /
                                           static_cast<double>(total))
                      : 1.0f;

        target = 0.40f + (0.35f * fraction);
        title = engine::i18n::key::loadingSyncResources;

        format_sync_stats(session_data, detail.data(), detail.size());

        if (session_data.catalog_complete &&
            session_data.resources->missing_count() == 0) {
            target = 0.75f;

            const std::string text(
                engine::i18n::tr(engine::i18n::key::netSyncDone));

            SDL_strlcpy(detail.data(), text.c_str(), detail.size());
        }

        break;
    }

    case loading_phase::Load: {
        const std::uint32_t pending = session_data.game->assets != nullptr
                                          ? session_data.game->assets->pending()
                                          : 0;

        target = load_phase_target(pending, session_data);
        title = engine::i18n::key::loadingLoadResources;

        const std::string text(
            engine::i18n::tr(load_phase_key(pending, session_data)));

        SDL_strlcpy(detail.data(), text.c_str(), detail.size());

        break;
    }

    case loading_phase::VoiceClone: {
        const voice_prep_state prep = voice_prep_progress(session_data);

        const float fraction =
            prep.total > 0
                ? static_cast<float>(prep.done) / static_cast<float>(prep.total)
                : 1.0f;

        target = 0.97f + (0.02f * fraction);

        voice_progress_text(prep, title, detail.data(), detail.size());

        break;
    }

    case loading_phase::Wait: {
        target = 0.99f;
        wait_progress(session_data, title, detail.data(), detail.size());
        break;
    }
    default:
        break;
    }

    session_data.progress_target = SDL_clamp(target, 0.0f, 1.0f);
    session_data.loading_title = engine::i18n::tr(title);
    session_data.loading_detail = detail.data();

    session_data.loading_error.clear();

    note_voice_failure(session_data);

    const float step = session_data.delta_time * 6.0f;

    session_data.progress_shown +=
        (session_data.progress_target - session_data.progress_shown) *
        SDL_min(1.0f, step);

    if (std::fabs(session_data.progress_target - session_data.progress_shown) <
        0.002f) {
        session_data.progress_shown = session_data.progress_target;
    }
}

void update_speed(session &session_data, std::uint64_t now) {
    if (session_data.speed_ticks == 0) {
        session_data.speed_ticks = now;
        return;
    }

    const std::uint64_t elapsed = now - session_data.speed_ticks;

    if (elapsed < sync_speed_window_ms) {
        return;
    }

    const bool receiving =
        download_active(session_data) || session_data.speed_received_bytes > 0;

    const std::uint64_t bytes = receiving ? session_data.speed_received_bytes
                                          : session_data.speed_sent_bytes;

    session_data.sync_speed =
        static_cast<float>(static_cast<double>(bytes) * 1000.0 /
                           static_cast<double>(elapsed)) /
        1048576.0f;

    session_data.speed_received_bytes = 0;
    session_data.speed_sent_bytes = 0;
    session_data.speed_ticks = now;
}
} // namespace manotete::game::net
