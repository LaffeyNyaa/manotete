#include "manotete/game/recording/playback_audio.h"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/media/audio.h"
#include "manotete/game/play/room.h"
#include "manotete/game/recording/playback_decode.h"
#include "manotete/game/recording/playback_history.h"
#include "manotete/game/recording/playback_output.h"
#include "manotete/game/recording/playback_timeline.h"
#include "manotete/game/recording/replay_state.h"
#include "manotete/game/recording/voice_clip_cache.h"

namespace manotete::game::recording {
struct playback_audio::impl {
    engine::media::audio *audio = nullptr;
    std::shared_ptr<const replay_source> source;
    std::shared_ptr<playback_detail::voice_decode_sink> sink;
    std::unique_ptr<playback_detail::playback_timeline> timeline;
    std::unique_ptr<playback_detail::playback_history> history;

    void collect(const play::room &room, std::uint64_t time_ms) const;

    void drain_history() const;
};

void playback_audio::impl::collect(const play::room &room,
                                   std::uint64_t time_ms) const {
    std::deque<std::shared_ptr<playback_detail::voice_decode_result>> results =
        playback_detail::take_decode_results(sink);

    for (const std::shared_ptr<playback_detail::voice_decode_result> &result :
         results) {
        if (result->history) {
            history->accept(*result);
        } else {
            timeline->accept(*result, room, time_ms);
        }
    }
}

void playback_audio::impl::drain_history() const {
    std::deque<std::shared_ptr<playback_detail::voice_decode_result>> results =
        playback_detail::take_decode_results(sink);

    std::deque<std::shared_ptr<playback_detail::voice_decode_result>> leftovers;

    for (const std::shared_ptr<playback_detail::voice_decode_result> &result :
         results) {
        if (result->history) {
            history->accept(*result);
        } else {
            leftovers.push_back(result);
        }
    }

    playback_detail::append_decode_results(sink, leftovers);
}

playback_audio::playback_audio(engine::core::task_pool &workers,
                               engine::media::audio *audio,
                               std::string directory)
    : impl_(std::make_unique<impl>()) {
    impl_->audio = audio;
    impl_->sink = std::make_shared<playback_detail::voice_decode_sink>();
    impl_->sink->cache = std::make_shared<playback_detail::voice_clip_cache>();

    impl_->timeline = std::make_unique<playback_detail::playback_timeline>(
        workers, audio, directory, impl_->sink, impl_.get());

    impl_->history = std::make_unique<playback_detail::playback_history>(
        workers, audio, std::move(directory), impl_->sink);
}

/// Stops only the voices this track started; those started by a replay or
/// backdrop that took the audio over keep sounding.
playback_audio::~playback_audio() {
    stop_history();

    playback_detail::playback_output::stop_owner_voices(impl_->audio,
                                                        impl_.get());
}

void playback_audio::attach(std::shared_ptr<const replay_source> source) {
    stop_history();

    impl_->source = std::move(source);
    impl_->timeline->attach(impl_->source);
    impl_->history->attach(impl_->source);
}

void playback_audio::update(const play::room &room, std::uint64_t time_ms) {
    impl_->collect(room, time_ms);

    if (impl_->source == nullptr) {
        return;
    }

    impl_->timeline->update(room, time_ms);
    impl_->history->advance(static_cast<std::uint64_t>(SDL_GetTicks()));
}

void playback_audio::resume(const play::room &room, std::uint64_t time_ms,
                            const std::vector<std::size_t> &voices) {
    if (impl_->source == nullptr) {
        return;
    }

    impl_->timeline->resume(room, time_ms, voices);
}

void playback_audio::stop() {
    impl_->history->stop();

    playback_detail::playback_output::stop_owner_voices(impl_->audio,
                                                        impl_.get());

    impl_->timeline->stop();
}

bool playback_audio::busy() const { return impl_->timeline->busy(); }

bool playback_audio::active(std::uint64_t time_ms) const {
    return impl_->timeline->active(time_ms);
}

bool playback_audio::history_available(std::uint32_t utterance) const {
    return impl_->history->available(utterance);
}

void playback_audio::play_history(std::uint32_t utterance) {
    impl_->history->play(utterance);
}

void playback_audio::stop_history() { impl_->history->stop(); }

bool playback_audio::history_playing() const {
    return impl_->history->playing();
}

void playback_audio::pump_history(std::uint64_t now_ms) {
    impl_->drain_history();
    impl_->history->advance(now_ms);
}
} // namespace manotete::game::recording
