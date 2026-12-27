#include "manotete/engine/media/audio.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "manotete/engine/media/audio_mixer.h"

namespace manotete::engine::media {
struct audio::impl {
    audio_mixer mixer;
};

audio::audio() : impl_(std::make_unique<impl>()) { impl_->mixer.open(); }

audio::~audio() { impl_->mixer.close(); }

void audio::set_music_volume(float volume) {
    impl_->mixer.set_music_volume(volume);
}

void audio::set_voice_volume(float volume) {
    impl_->mixer.set_voice_volume(volume);
}

void audio::set_rule(voice_rule rule) {
    impl_->mixer.set_rule(std::move(rule));
}

void audio::set_listener(const voice_listener &listener) {
    impl_->mixer.set_listener(listener);
}

void audio::append_voice(std::uint32_t speaker, std::uint32_t utterance,
                         const clip &chunk, const voice_pose &source, bool last,
                         const void *owner) {
    impl_->mixer.append_voice({.speaker = speaker, .utterance = utterance},
                              chunk, source, last, owner);
}

void audio::append_dry_voice(const clip &chunk, const void *owner) {
    impl_->mixer.append_dry_voice(chunk, owner);
}

void audio::stop_voices(const void *owner) { impl_->mixer.stop_voices(owner); }

void audio::play_music(const std::string &path, float gain, bool loop,
                       float fade_seconds) {
    impl_->mixer.play_music(path, gain, loop, fade_seconds);
}

void audio::stop_music(float fade_seconds) {
    impl_->mixer.stop_music(fade_seconds);
}

void audio::set_music_loop(bool loop) { impl_->mixer.set_music_loop(loop); }

bool audio::music_ended() { return impl_->mixer.music_ended(); }

bool audio::music_active() const { return impl_->mixer.music_active(); }

bool audio::music_failed() { return impl_->mixer.music_failed(); }

clip audio::decode_fn::operator()(const std::string &path) const {
    return decode(path);
}

clip audio::decode_fn::operator()(const std::string &path,
                                  int sample_rate) const {
    return decode(path, sample_rate);
}

void audio::to_pcm16_fn::operator()(const float *samples, std::size_t count,
                                    std::int16_t *out) const {
    to_pcm16(samples, count, out);
}

std::vector<std::int16_t>
audio::to_pcm16_fn::operator()(const clip &source) const {
    return to_pcm16(source);
}
} // namespace manotete::engine::media
