#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/media/audio.h"
#include "manotete/game/net/session.h"
#include "manotete/game/play/presentation.h"

namespace manotete::game::net {
namespace {
/** Most utterances retained for history playback; the oldest drop first, and a
    dropped utterance shows a disabled button instead of a re-synthesis. */
constexpr std::size_t retained_voice_limit = 128;

/** Cap on retained PCM, 32 MiB, so a long talkative session cannot grow without
    bound. */
constexpr std::size_t retained_voice_bytes_limit =
    std::size_t{32} * 1024 * 1024;

/** Cap on the PCM of one utterance, 16 MiB. The total alone would let a single
    stream that never terminates crowd out every clip the panel could otherwise
    replay, and would keep appending to one buffer until the allocation fails.
 */
constexpr std::size_t retained_voice_utterance_bytes_limit =
    std::size_t{16} * 1024 * 1024;

/** Stops keeping one utterance once it passed its own budget, and says so once:
    a degraded clip the panel can still play beats an out-of-memory client, and
    the notice belongs here because this is where the budget lives. */
void cap_retained_voice(retained_voice &entry) {
    if (entry.capped) {
        return;
    }

    entry.capped = true;

    engine::core::log_warning(engine::i18n::key::logVoiceBufferCapped,
                              entry.utterance);
}

bool history_mentions(const play::room &target, std::uint32_t utterance) {
    return std::ranges::any_of(
        target.history, [utterance](const play::history_line &line) {
            return std::ranges::find(line.utterances, utterance) !=
                   line.utterances.end();
        });
}

const retained_voice *find_retained_voice(const session &session_data,
                                          std::uint32_t utterance) {
    const auto found = std::ranges::find_if(
        session_data.retained_voices, [utterance](const retained_voice &entry) {
            return entry.utterance == utterance;
        });

    return found != session_data.retained_voices.end() ? &*found : nullptr;
}

/** Sounds the history utterance the client picked and reports whether it
    started; a missing or unfinished retention entry cannot sound. */
bool start_history_clip(session &session_data) {
    play::history_voice_playback &voice = session_data.history_voice;

    const retained_voice *entry =
        find_retained_voice(session_data, voice.utterance);

    if (entry == nullptr || !entry->complete || entry->samples.empty() ||
        entry->sample_rate <= 0 || session_data.game == nullptr ||
        session_data.game->audio == nullptr) {
        return false;
    }

    engine::media::clip clip;
    clip.samples = entry->samples;
    clip.sample_rate = entry->sample_rate;

    session_data.game->audio->append_dry_voice(clip, &voice.owner);

    const std::uint64_t duration =
        static_cast<std::uint64_t>(entry->samples.size()) * 1000u /
        static_cast<std::uint64_t>(entry->sample_rate);

    voice.loading = false;

    voice.end_ms = static_cast<std::uint64_t>(SDL_GetTicks()) +
                   std::max<std::uint64_t>(duration, 1);

    return true;
}
} // namespace

bool retain_voice_chunk(session &session_data, std::uint32_t utterance,
                        std::span<const float> samples, int sample_rate,
                        bool last) {
    if (utterance == 0) {
        return true;
    }

    retained_voice *entry = nullptr;

    for (retained_voice &candidate : session_data.retained_voices) {
        if (candidate.utterance == utterance) {
            entry = &candidate;
            break;
        }
    }

    if (entry == nullptr) {
        /** A chunk larger than the whole cap can never be kept; dropping it
            before the eviction below leaves the cache intact. */
        if (samples.size() * sizeof(float) > retained_voice_bytes_limit) {
            return true;
        }

        /** The room broadcasts voice chunks for scenes this listener cannot
            hear; keeping those would evict the audio its own history shows. */
        if (!history_mentions(session_data, utterance)) {
            return true;
        }

        while (!session_data.retained_voices.empty() &&
               (session_data.retained_voices.size() >= retained_voice_limit ||
                session_data.retained_voice_size +
                        (samples.size() * sizeof(float)) >
                    retained_voice_bytes_limit)) {
            session_data.retained_voice_size -=
                session_data.retained_voices.front().samples.size() *
                sizeof(float);

            session_data.retained_voices.pop_front();
        }

        retained_voice created;
        created.utterance = utterance;
        created.sample_rate = sample_rate;

        session_data.retained_voices.push_back(std::move(created));
        entry = &session_data.retained_voices.back();
    }

    if (sample_rate > 0) {
        entry->sample_rate = sample_rate;
    }

    const std::size_t incoming = samples.size() * sizeof(float);
    const std::size_t kept = entry->samples.size() * sizeof(float);

    if (!samples.empty() &&
        kept + incoming > retained_voice_utterance_bytes_limit) {
        cap_retained_voice(*entry);
    }

    if (!samples.empty() && !entry->capped) {
        entry->samples.insert(entry->samples.end(), samples.begin(),
                              samples.end());

        session_data.retained_voice_size += incoming;
    }

    if (last) {
        entry->complete = true;
    }

    return !entry->capped;
}

bool session::history_voice_available(std::uint32_t utterance) const {
    if (utterance == 0) {
        return false;
    }

    const retained_voice *entry = find_retained_voice(*this, utterance);

    return entry != nullptr && entry->complete && !entry->samples.empty() &&
           entry->sample_rate > 0;
}

void session::play_history_voice(std::uint32_t utterance) {
    stop_history_voice();

    if (!history_voice_available(utterance)) {
        return;
    }

    history_voice.utterance = utterance;
    history_voice.playing = true;
    history_voice.loading = false;
    history_voice.end_ms = 0;

    if (!start_history_clip(*this)) {
        stop_history_voice();
    }
}

void session::stop_history_voice() {
    const bool active = history_voice.playing || history_voice.loading ||
                        history_voice.utterance != 0;

    history_voice.playing = false;
    history_voice.loading = false;
    history_voice.utterance = 0;
    history_voice.end_ms = 0;

    if (active && game != nullptr && game->audio != nullptr) {
        game->audio->stop_voices(&history_voice.owner);
    }
}

bool session::history_voice_playing() const { return history_voice.playing; }
} // namespace manotete::game::net
