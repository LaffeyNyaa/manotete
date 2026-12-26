#include "manotete/game/video/soundtrack_mixer.h"

#include <cstddef>
#include <exception>
#include <stdexcept>
#include <string>

#include "manotete/engine/media/audio.h"
#include "manotete/engine/media/audio_codec.h"
#include "manotete/game/video/export_audio_internal_types.h"

namespace manotete::game::video::detail {
/// Decodes the line's voice and switches the looping music track when the line
/// asks for another one.
/// @param plan Precomputed measurements reused by layout.
/// @param index Zero-based index into the line list.
/// @throws std::runtime_error when the operation rejects its input or fails.
void soundtrack_mixer::start_line(const export_plan &plan, std::size_t index) {
    const export_line &line = plan.lines.at(index);

    voice_active_ = false;
    voice_clip_ = engine::media::clip{};
    voice_filter_ = engine::media::wall_filter{};
    voice_mode_ = engine::media::reverb_send::Dry;
    voice_position_ = 0.0;
    voice_step_ = 1.0;

    if (!line.voice_path.empty()) {
        try {
            voice_clip_ = engine::media::decode(line.voice_path);
        } catch (const std::exception &) {
            throw std::runtime_error("cannot decode voice: " + line.voice_path);
        }

        if (voice_clip_.sample_rate <= 0) {
            throw std::runtime_error("cannot decode voice: " + line.voice_path);
        }

        voice_active_ = !voice_clip_.samples.empty();

        voice_step_ = static_cast<double>(voice_clip_.sample_rate) /
                      static_cast<double>(export_audio_rate);

        voice_mode_ = line.indoor_echo && line.scene.has_value()
                          ? engine::media::reverb_send::Indoor
                          : engine::media::reverb_send::Dry;
    }

    if (line.music_path != music_path_) {
        music_path_ = line.music_path;
        music_active_ = false;
        music_clip_ = engine::media::stereo_clip{};
        music_position_ = 0;

        if (!music_path_.empty()) {
            try {
                music_clip_ = engine::media::audio_detail::audio_codec::
                    decode_music_stereo(music_path_, export_audio_rate);
            } catch (const std::exception &) {
                throw std::runtime_error("cannot decode music: " + music_path_);
            }

            music_gain_ = engine::media::music_playback_gain(line.music_gain,
                                                             plan.music_volume);

            music_active_ = music_clip_.frame_count() > 0U;
        }
    }
}

/// Decodes the voice and switches the looping music track for every timeline
/// line the playhead at `frame` has reached.
/// @param plan Precomputed measurements reused by layout.
/// @param timeline Read-only export_timeline borrowed for the call.
/// @param frames_per_video_frame Output frames one timeline frame covers.
/// @param frame Position in the soundtrack being mixed, in output samples.
/// @throws std::runtime_error when a voice or music track cannot be decoded.
void soundtrack_mixer::start_due_lines(const export_plan &plan,
                                       const export_timeline &timeline,
                                       std::size_t frames_per_video_frame,
                                       std::size_t frame) {
    while (next_line_ < timeline.lines.size() &&
           static_cast<std::size_t>(timeline.lines.at(next_line_).start_frame) *
                   frames_per_video_frame <=
               frame) {
        start_line(plan, next_line_);
        ++next_line_;
    }
}

/// Adds the current voice's interpolated sample to the frame's levels.
/// @param gains Read-only engine::media::voice_gains borrowed for the call.
/// @param reverb Borrowed engine::media::voice_reverb supplied by the caller.
/// @param levels Borrowed engine::media::stereo_frame supplied by the caller.
void soundtrack_mixer::mix_voice(const engine::media::voice_gains &gains,
                                 engine::media::voice_reverb &reverb,
                                 engine::media::stereo_frame &levels) {
    if (!voice_active_) {
        return;
    }

    const auto source = static_cast<std::size_t>(voice_position_);

    if (voice_clip_.samples.size() <= source) {
        voice_active_ = false;
        return;
    }

    const float first = voice_clip_.samples.at(source);

    const float second = source + 1U < voice_clip_.samples.size()
                             ? voice_clip_.samples.at(source + 1U)
                             : first;

    const auto fraction =
        static_cast<float>(voice_position_ - static_cast<double>(source));

    const float value = first + ((second - first) * fraction);

    const float mono_gain = 0.5F * (gains.left + gains.right);

    const float mixed =
        reverb.send(value, voice_mode_, voice_filter_, mono_gain);

    *levels.left += mixed * gains.left;
    *levels.right += mixed * gains.right;
    voice_position_ += voice_step_;
}

/// Adds the looping music track's frame to the levels.
/// @param levels Borrowed engine::media::stereo_frame supplied by the caller.
void soundtrack_mixer::mix_music(engine::media::stereo_frame &levels) {
    if (!music_active_) {
        return;
    }

    const std::size_t music_frames = music_clip_.frame_count();

    *levels.left += music_clip_.samples.at(music_position_ * 2U) * music_gain_;

    *levels.right +=
        music_clip_.samples.at((music_position_ * 2U) + 1U) * music_gain_;

    ++music_position_;

    if (music_position_ >= music_frames) {
        music_position_ = 0;
    }
}

/// @return Samples mixed so far, one per output frame.
std::size_t soundtrack_mixer::sample() const { return sample_; }

/// Counts the block just mixed.
/// @param frames Output frames written by the block.
void soundtrack_mixer::advance(std::size_t frames) { sample_ += frames; }
} // namespace manotete::game::video::detail
