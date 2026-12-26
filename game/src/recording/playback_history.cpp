#include "manotete/game/recording/playback_history.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <ranges>
#include <string>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/task_pool.h"
#include "manotete/engine/media/audio.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/recording/definition.h"
#include "manotete/game/recording/event.h"
#include "manotete/game/recording/playback_output.h"
#include "manotete/game/recording/replay_state.h"
#include "manotete/game/recording/voice_clip_cache.h"

namespace manotete::game::recording::playback_detail {
struct playback_history::impl {
    engine::core::task_pool *workers = nullptr;
    engine::media::audio *audio = nullptr;
    std::string directory;
    std::shared_ptr<voice_decode_sink> sink;
    std::shared_ptr<const replay_source> source;

    /// The history utterance this track plays.
    play::history_voice_playback history;

    /// Recorded voice event of each utterance, filled by the loading worker and
    /// shared through the immutable source, so a history button reaches its
    /// file without scanning the journal on every click.
    const std::map<std::uint32_t, std::size_t> *events = nullptr;

    /// Invalidates a history decode still running on a worker when the player
    /// stops or switches the utterance.
    std::uint64_t epoch = 0;

    bool start_clip(const engine::media::clip &clip, std::uint64_t now);

    [[nodiscard]] bool request(std::uint32_t utterance,
                               const std::string &path) const;

    void finish();
};

bool playback_history::impl::start_clip(const engine::media::clip &clip,
                                        std::uint64_t now) {
    if (!playback_output::append_history_voice(audio, clip, &history.owner)) {
        return false;
    }

    const std::uint64_t duration =
        static_cast<std::uint64_t>(clip.samples.size()) * 1000U /
        static_cast<std::uint64_t>(clip.sample_rate);

    history.loading = false;
    history.end_ms = now + std::max<std::uint64_t>(duration, 1);

    return true;
}

bool playback_history::impl::request(std::uint32_t utterance,
                                     const std::string &path) const {
    const std::uint64_t current_epoch = epoch;

    return playback_decode::submit_voice_decode(
        *workers, sink, 0, current_epoch, path, false, 0, true, utterance);
}

void playback_history::impl::finish() {
    const bool active =
        history.playing || history.loading || history.utterance != 0;

    ++epoch;

    history.playing = false;
    history.loading = false;
    history.utterance = 0;
    history.end_ms = 0;

    if (active) {
        playback_output::stop_owner_voices(audio, &history.owner);
    }
}

playback_history::playback_history(engine::core::task_pool &workers,
                                   engine::media::audio *audio,
                                   std::string directory,
                                   std::shared_ptr<voice_decode_sink> sink)
    : impl_(std::make_unique<impl>()) {
    impl_->workers = &workers;
    impl_->audio = audio;
    impl_->directory = std::move(directory);
    impl_->sink = std::move(sink);
}

playback_history::~playback_history() = default;

void playback_history::attach(std::shared_ptr<const replay_source> source) {
    impl_->source = std::move(source);

    impl_->events = impl_->source != nullptr
                        ? impl_->source->utterance_events.get()
                        : nullptr;
}

bool playback_history::available(std::uint32_t utterance) const {
    if (utterance == 0 || impl_->source == nullptr ||
        impl_->events == nullptr) {
        return false;
    }

    const auto found = impl_->events->find(utterance);

    if (found == impl_->events->end() ||
        found->second >= impl_->source->events.size()) {
        return false;
    }

    const std::vector<std::uint32_t> &playable =
        impl_->source->available_utterances;

    return std::ranges::binary_search(playable, utterance);
}

void playback_history::play(std::uint32_t utterance) {
    stop();

    if (!available(utterance)) {
        return;
    }

    impl_->history.utterance = utterance;
    impl_->history.playing = true;
    impl_->history.loading = false;
    impl_->history.end_ms = 0;

    const auto found = impl_->events->find(utterance);
    const voice_event &voice = impl_->source->events.at(found->second).voice;

    const std::string path =
        definition::voice_path(impl_->directory, voice.file);

    if (const std::shared_ptr<const engine::media::clip> cached =
            impl_->sink->cache->find(path);
        cached != nullptr) {
        if (!impl_->start_clip(*cached,
                               static_cast<std::uint64_t>(SDL_GetTicks()))) {
            impl_->finish();
        }

        return;
    }

    impl_->history.loading = true;

    if (!impl_->request(utterance, path)) {
        impl_->finish();
    }
}

void playback_history::stop() { impl_->finish(); }

bool playback_history::playing() const { return impl_->history.playing; }

void playback_history::accept(voice_decode_result &result) {
    if (result.epoch != impl_->epoch || !impl_->history.playing ||
        !impl_->history.loading ||
        result.utterance != impl_->history.utterance) {
        return;
    }

    impl_->history.loading = false;

    if (!result.ok || result.clip == nullptr ||
        !impl_->start_clip(*result.clip,
                           static_cast<std::uint64_t>(SDL_GetTicks()))) {
        impl_->finish();
    }
}

void playback_history::advance(std::uint64_t now) {
    if (!impl_->history.playing || impl_->history.loading ||
        impl_->history.end_ms == 0) {
        return;
    }

    if (now < impl_->history.end_ms) {
        return;
    }

    impl_->finish();
}
} // namespace manotete::game::recording::playback_detail
