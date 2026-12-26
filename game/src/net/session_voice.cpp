#include "manotete/game/net/session_voice.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <ranges>
#include <span>
#include <utility>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/media/audio.h"
#include "manotete/game/net/session.h"
#include "manotete/game/net/session_context.h"
#include "manotete/game/play/presentation.h"

namespace manotete::game::net {
struct session_voice::impl {
    session *session_;

    explicit impl(session &owner) : session_(&owner) {}

    static void cap_retained_voice(retained_voice &entry);
};

session_voice::session_voice(session &owner)
    : impl_(std::make_unique<impl>(owner)) {}

session_voice::~session_voice() = default;

void session_voice::impl::cap_retained_voice(retained_voice &entry) {
    if (entry.capped) {
        return;
    }

    entry.capped = true;

    engine::core::log_warning(engine::i18n::key::logVoiceBufferCapped,
                              entry.utterance);
}

namespace {
constexpr std::size_t retained_voice_limit = 128;

constexpr std::size_t retained_voice_bytes_limit =
    std::size_t{32} * 1024 * 1024;

constexpr std::size_t retained_voice_utterance_bytes_limit =
    std::size_t{16} * 1024 * 1024;

bool history_mentions(const play::room &target, std::uint32_t utterance) {
    return std::ranges::any_of(
        target.history, [utterance](const play::history_line &line) {
            return std::ranges::find(line.utterances, utterance) !=
                   line.utterances.end();
        });
}
} // namespace

[[nodiscard]] const retained_voice *
session_voice::find_retained_voice(std::uint32_t utterance) const {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    const auto found = std::ranges::find_if(
        ctx.retained_voices, [utterance](const retained_voice &entry) {
            return entry.utterance == utterance;
        });

    return found != ctx.retained_voices.end() ? &*found : nullptr;
}

/// Sounds the history utterance the client picked and reports whether it
/// started; a missing or unfinished retention entry cannot sound.
/// @return True when the operation succeeded; false on refusal or failure.
/// @throws std::bad_alloc when allocating, formatting or logging.
[[nodiscard]] bool session_voice::start_history_clip() {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    play::history_voice_playback &voice = ctx.history_voice;

    const retained_voice *entry = session_.find_retained_voice(voice.utterance);

    if (entry == nullptr || !entry->complete || entry->samples.empty() ||
        entry->sample_rate <= 0 || ctx.game == nullptr ||
        ctx.game->audio() == nullptr) {
        return false;
    }

    engine::media::clip clip;
    clip.samples = entry->samples;
    clip.sample_rate = entry->sample_rate;

    ctx.game->audio()->append_dry_voice(clip, &voice.owner);

    const std::uint64_t duration =
        static_cast<std::uint64_t>(entry->samples.size()) * 1000U /
        static_cast<std::uint64_t>(entry->sample_rate);

    voice.loading = false;

    voice.end_ms = static_cast<std::uint64_t>(SDL_GetTicks()) +
                   std::max<std::uint64_t>(duration, 1);

    return true;
}

[[nodiscard]] bool
session_voice::retain_voice_chunk(std::uint32_t utterance,
                                  std::span<const float> samples,
                                  int sample_rate, bool last) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (utterance == 0) {
        return true;
    }

    retained_voice *entry = nullptr;

    for (retained_voice &candidate : ctx.retained_voices) {
        if (candidate.utterance == utterance) {
            entry = &candidate;
            break;
        }
    }

    if (entry == nullptr) {
        // A chunk larger than the whole cap can never be kept; dropping it
        // before the eviction below leaves the cache intact.
        if (samples.size() * sizeof(float) > retained_voice_bytes_limit) {
            return true;
        }

        // The room broadcasts voice chunks for scenes this listener cannot
        // hear; keeping those would evict the audio its own history shows.
        if (!history_mentions(*ctx.room, utterance)) {
            return true;
        }

        while (!ctx.retained_voices.empty() &&
               (ctx.retained_voices.size() >= retained_voice_limit ||
                ctx.retained_voice_size + (samples.size() * sizeof(float)) >
                    retained_voice_bytes_limit)) {
            ctx.retained_voice_size -=
                ctx.retained_voices.front().samples.size() * sizeof(float);

            ctx.retained_voices.pop_front();
        }

        retained_voice created;
        created.utterance = utterance;
        created.sample_rate = sample_rate;

        ctx.retained_voices.push_back(std::move(created));
        entry = &ctx.retained_voices.back();
    }

    if (sample_rate > 0) {
        entry->sample_rate = sample_rate;
    }

    const std::size_t incoming = samples.size() * sizeof(float);
    const std::size_t kept = entry->samples.size() * sizeof(float);

    if (!samples.empty() &&
        kept + incoming > retained_voice_utterance_bytes_limit) {
        impl::cap_retained_voice(*entry);
    }

    if (!samples.empty() && !entry->capped) {
        entry->samples.insert(entry->samples.end(), samples.begin(),
                              samples.end());

        ctx.retained_voice_size += incoming;
    }

    if (last) {
        entry->complete = true;
    }

    return !entry->capped;
}

bool session_voice::history_voice_available(std::uint32_t utterance) const {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    if (utterance == 0) {
        return false;
    }

    const retained_voice *entry = find_retained_voice(utterance);

    return entry != nullptr && entry->complete && !entry->samples.empty() &&
           entry->sample_rate > 0;
}

void session_voice::play_history_voice(std::uint32_t utterance) {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    stop_history_voice();

    if (!history_voice_available(utterance)) {
        return;
    }

    ctx.history_voice.utterance = utterance;
    ctx.history_voice.playing = true;
    ctx.history_voice.loading = false;
    ctx.history_voice.end_ms = 0;

    if (!start_history_clip()) {
        stop_history_voice();
    }
}

void session_voice::stop_history_voice() {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();

    const bool active = ctx.history_voice.playing ||
                        ctx.history_voice.loading ||
                        ctx.history_voice.utterance != 0;

    ctx.history_voice.playing = false;
    ctx.history_voice.loading = false;
    ctx.history_voice.utterance = 0;
    ctx.history_voice.end_ms = 0;

    if (active && ctx.game != nullptr && ctx.game->audio() != nullptr) {
        ctx.game->audio()->stop_voices(&ctx.history_voice.owner);
    }
}

bool session_voice::history_voice_playing() const {
    [[maybe_unused]] auto &session_ = *impl_->session_;
    [[maybe_unused]] auto &ctx = session_.context();
    return ctx.history_voice.playing;
}
} // namespace manotete::game::net
