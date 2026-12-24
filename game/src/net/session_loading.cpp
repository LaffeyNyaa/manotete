#include "manotete/game/net/session_loading.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>

#include <SDL3/SDL.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/assets/voice.h"
#include "manotete/game/net/resource_store.h"
#include "manotete/game/net/session.h"
#include "manotete/game/net/session_context.h"
#include "manotete/game/net/voice_prep.h"
#include "manotete/game/text/utf8.h"

namespace manotete::game::net {
struct session_loading::impl {
    session *session_;

    explicit impl(session &owner) : session_(&owner) {}
};

session_loading::session_loading(session &owner)
    : impl_(std::make_unique<impl>(owner)) {}

session_loading::~session_loading() = default;

namespace {
constexpr std::uint64_t sync_speed_window_ms = 1000;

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

struct session_loading_io {
    static void store_line(char *detail, std::size_t capacity,
                           std::string_view value) {
        if (detail == nullptr || capacity == 0) {
            return;
        }

        // The detail line carries names the room or another machine supplied,
        // so a truncation steps back off a split sequence instead of handing
        // the loading screen a dangling lead byte.
        const std::size_t length =
            text::utf8_prefix_length(value, capacity - 1);

        const std::span<char> out{detail, capacity};

        std::ranges::copy_n(value.begin(), static_cast<std::ptrdiff_t>(length),
                            out.begin());

        out.subspan(length, 1).front() = '\0';
    }
};
} // namespace

void session_loading::wait_detail(char *detail, std::size_t capacity) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (ctx.wait_player != ctx.room->self_id) {
        session_player *player = ctx.room->player_by_id(ctx.wait_player);

        if (player != nullptr) {
            const std::string name{wire_text(player->info.nickname)};

            if (!name.empty()) {
                session_loading_io::store_line(
                    detail, capacity,
                    engine::i18n::format(engine::i18n::key::netWaitPlayer,
                                         name));

                return;
            }
        }
    }

    if (ctx.wait_reason == accept_wait::Resources && ctx.wait_missing > 0) {
        session_loading_io::store_line(
            detail, capacity,
            engine::i18n::format(engine::i18n::key::netWaitMissing,
                                 ctx.wait_missing));
    }
}

/// The host clones the voices of the roles it supplies, and a joining client
/// prepares the ones it plays; both show the same counts.
/// @param prep Read-only voice_prep_state borrowed for the call.
/// @param title Borrowed UTF-8 text; must outlive the call.
/// @param detail Additional context recorded for diagnostics.
/// @param capacity Maximum number of entries kept before eviction.
/// @throws std::bad_alloc when drawing, formatting or allocating state.
void voice_progress_text(const voice_prep_state &prep, std::string_view &title,
                         char *detail, std::size_t capacity) {
    title = engine::i18n::key::loadingVoiceClone;

    session_loading_io::store_line(
        detail, capacity,
        engine::i18n::format(engine::i18n::key::loadingVoiceCloneDetail,
                             prep.done, prep.total));
}

/// Whether a resource transfer is still running, so the wait screen keeps
/// showing the sync line while the player waits for others.
/// @return True when the operation succeeded; false on refusal or failure.
[[nodiscard]] bool session_loading::sync_transfer_active() const {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();
    return session_.download_active() || !ctx.upload_data.empty();
}

/// The asset label the sync line names, matching the Sync phase wording.
/// @return Borrowed UTF-8 text valid while the underlying state lives.
[[nodiscard]] std::string_view session_loading::sync_asset_label() const {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    const std::optional<int> index = session_.active_download_index();

    if (index.has_value()) {
        const resource_entry *entry =
            ctx.resources->at(static_cast<std::size_t>(*index));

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

/// Fills the localized speed + MB/MB line for an active download, or for the
/// upload of the file currently being sent when nothing is coming down.
/// @param detail Additional context recorded for diagnostics.
/// @param capacity Maximum number of entries kept before eviction.
/// @throws std::bad_alloc when allocating, formatting or logging.
void session_loading::format_sync_stats(char *detail,
                                        std::size_t capacity) const {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    std::uint64_t available = 0;
    std::uint64_t total = 0;

    if (session_.download_active()) {
        available = ctx.resources->received_bytes();
        total = ctx.resources->total_bytes();
    } else {
        available =
            SDL_min(static_cast<std::uint64_t>(ctx.upload_index) * chunk_size,
                    static_cast<std::uint64_t>(ctx.upload_data.size()));

        total = ctx.upload_data.size();
    }

    const std::string label(engine::i18n::tr(session_.sync_asset_label()));

    session_loading_io::store_line(
        detail, capacity,
        engine::i18n::format(
            engine::i18n::key::netSyncStats, label,
            static_cast<double>(ctx.sync_speed),
            static_cast<double>(static_cast<float>(available) / 1048576.0F),
            static_cast<double>(static_cast<float>(total) / 1048576.0F)));
}

/// The load-phase bar: near-done once textures still upload, else the share
/// of the per-player load tasks this machine has run.
/// @param pending Count or index used by pending.
/// @return Computed value in the units of the surrounding layout.
[[nodiscard]] float
session_loading::load_phase_target(std::uint32_t pending) const {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (pending > 0) {
        return 0.97F;
    }

    const float fraction = ctx.load_tasks > 0
                               ? static_cast<float>(ctx.load_task) /
                                     static_cast<float>(ctx.load_tasks)
                               : 1.0F;

    return 0.78F + (0.20F * fraction);
}

[[nodiscard]] std::string_view
session_loading::load_phase_key(std::uint32_t pending) const {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (pending > 0) {
        return engine::i18n::key::netUploadingTextures;
    }

    if (ctx.load_task == 0) {
        return engine::i18n::key::netReadingMaps;
    }

    return engine::i18n::key::netReadingCharacters;
}

/// The held-before-the-door display: entering, or the reason the host keeps
/// this machine waiting, plus live sync stats while bytes still move.
/// @param title Borrowed UTF-8 text; must outlive the call.
/// @param detail Additional context recorded for diagnostics.
/// @param capacity Maximum number of entries kept before eviction.
/// @throws std::exception when a called operation fails or allocates.
void session_loading::wait_progress(std::string_view &title, char *detail,
                                    std::size_t capacity) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    const bool entering = !ctx.wait_status_received ||
                          ctx.wait_reason == accept_wait::None ||
                          (ctx.wait_reason == accept_wait::Ready &&
                           ctx.wait_player == ctx.room->self_id);

    if (entering) {
        title = engine::i18n::key::netEnteringRoom;
    } else {
        title = wait_title(ctx.wait_reason);
        session_.wait_detail(detail, capacity);
    }

    if (!session_.sync_transfer_active()) {
        return;
    }

    std::array<char, reason_capacity * 2> sync_detail{};

    session_.format_sync_stats(sync_detail.data(), sync_detail.size());

    ctx.loading_sync_detail = sync_detail.data();
}

/// Voice trouble never stops the loading bar, but the screen must say the
/// room now runs without it.
/// @throws std::bad_alloc when allocating state or buffers.
void session_loading::note_voice_failure() {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    const bool in_voice_phase =
        ctx.loading_step == loading_phase::VoiceClone ||
        (ctx.loading_step == loading_phase::StartServer &&
         ctx.boot == boot_step::VoiceClone);

    if (!in_voice_phase || ctx.voice == nullptr ||
        ctx.voice->failure_count() == 0) {
        return;
    }

    const auto failures =
        static_cast<unsigned long long>(ctx.voice->failure_count());

    const std::string reason = ctx.voice->failure();

    if (reason.empty()) {
        ctx.loading_error = engine::i18n::format(
            engine::i18n::key::loadingVoiceFailed, failures);

        return;
    }

    ctx.loading_error = engine::i18n::format(
        engine::i18n::key::loadingVoiceFailedReason, failures, reason.c_str());
}

void session_loading::update_progress() {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    ctx.loading_sync_detail.clear();

    float target = 0.0F;
    std::string_view title = engine::i18n::key::loadingTitle;
    std::array<char, reason_capacity * 2> detail{};

    switch (ctx.loading_step) {
    case loading_phase::StartServer: {
        target = session_.boot_progress();

        if (ctx.boot == boot_step::VoiceClone) {
            const voice_prep_state prep = session_.voice_prep_progress();
            voice_progress_text(prep, title, detail.data(), detail.size());
            break;
        }

        title = engine::i18n::key::loadingStartServer;

        const std::string text(engine::i18n::tr(session_.boot_detail_key()));

        SDL_strlcpy(detail.data(), text.c_str(), detail.size());

        break;
    }

    case loading_phase::Sync: {
        const std::uint64_t total = ctx.resources->total_bytes();

        const std::uint64_t available = ctx.resources->received_bytes();

        const float fraction =
            total > 0 ? static_cast<float>(static_cast<double>(available) /
                                           static_cast<double>(total))
                      : 1.0F;

        target = 0.40F + (0.35F * fraction);
        title = engine::i18n::key::loadingSyncResources;

        session_.format_sync_stats(detail.data(), detail.size());

        if (ctx.catalog_complete && ctx.resources->missing_count() == 0) {
            target = 0.75F;

            const std::string text(
                engine::i18n::tr(engine::i18n::key::netSyncDone));

            SDL_strlcpy(detail.data(), text.c_str(), detail.size());
        }

        break;
    }

    case loading_phase::Load: {
        const std::uint32_t pending =
            ctx.game->assets() != nullptr ? ctx.game->assets()->pending() : 0;

        target = session_.load_phase_target(pending);
        title = engine::i18n::key::loadingLoadResources;

        const std::string text(
            engine::i18n::tr(session_.load_phase_key(pending)));

        SDL_strlcpy(detail.data(), text.c_str(), detail.size());

        break;
    }

    case loading_phase::VoiceClone: {
        const voice_prep_state prep = session_.voice_prep_progress();

        const float fraction =
            prep.total > 0
                ? static_cast<float>(prep.done) / static_cast<float>(prep.total)
                : 1.0F;

        target = 0.97F + (0.02F * fraction);

        voice_progress_text(prep, title, detail.data(), detail.size());

        break;
    }

    case loading_phase::Wait: {
        target = 0.99F;
        session_.wait_progress(title, detail.data(), detail.size());
        break;
    }
    default:
        break;
    }

    ctx.progress_target = SDL_clamp(target, 0.0F, 1.0F);
    ctx.loading_title = engine::i18n::tr(title);
    ctx.loading_detail = detail.data();

    ctx.loading_error.clear();

    session_.note_voice_failure();

    const float step = ctx.delta_time * 6.0F;

    ctx.progress_shown +=
        (ctx.progress_target - ctx.progress_shown) * SDL_min(1.0F, step);

    if (std::fabs(ctx.progress_target - ctx.progress_shown) < 0.002F) {
        ctx.progress_shown = ctx.progress_target;
    }
}

void session_loading::update_speed(std::uint64_t now) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (ctx.speed_ticks == 0) {
        ctx.speed_ticks = now;
        return;
    }

    const std::uint64_t elapsed = now - ctx.speed_ticks;

    if (elapsed < sync_speed_window_ms) {
        return;
    }

    const bool receiving =
        session_.download_active() || ctx.speed_received_bytes > 0;

    const std::uint64_t bytes =
        receiving ? ctx.speed_received_bytes : ctx.speed_sent_bytes;

    ctx.sync_speed = static_cast<float>(static_cast<double>(bytes) * 1000.0 /
                                        static_cast<double>(elapsed)) /
                     1048576.0F;

    ctx.speed_received_bytes = 0;
    ctx.speed_sent_bytes = 0;
    ctx.speed_ticks = now;
}
} // namespace manotete::game::net
