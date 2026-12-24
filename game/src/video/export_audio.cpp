#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <fstream>
#include <ios>
#include <ranges>
#include <stdexcept>
#include <string>
#include <vector>

#include "manotete/engine/media/audio.h"
#include "manotete/engine/media/audio_codec.h"
#include "manotete/engine/media/voice_reverb.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/core/byte_cast.h"
#include "manotete/game/play/voice_rules.h"
#include "manotete/game/video/timeline.h"

namespace manotete::game::video {
namespace {
constexpr int export_audio_rate = 48000;
constexpr std::size_t export_block_frames = 4800U;
constexpr float export_pcm_scale = 32767.0F;

/// The duration pass decodes every voice up front, so it owns a fixed small
/// share of the preparation bar and the streaming mix owns the rest.
constexpr float export_decode_progress_share = 0.30F;

enum class mix_status : std::uint8_t {
    Finished,
    Cancelled,
};

/// One streaming block's worth of decode cursors: which line has begun and how
/// far its voice and music have advanced.
struct soundtrack_mixer {
    std::size_t next_line = 0;
    std::size_t sample = 0;

    engine::media::clip voice_clip;
    engine::media::wall_filter voice_filter;
    engine::media::reverb_send voice_mode = engine::media::reverb_send::Dry;
    double voice_position = 0.0;
    double voice_step = 1.0;
    bool voice_active = false;

    engine::media::stereo_clip music_clip;
    std::string music_path;
    float music_gain = 0.0F;
    std::size_t music_position = 0;
    bool music_active = false;
};

/// Decodes the line's voice and switches the looping music track when the line
/// asks for another one.
/// @param mixer Mixer holding the live channel gains.
/// @param plan Precomputed measurements reused by layout.
/// @param index Zero-based index into the surrounding list.
/// @throws std::runtime_error when the operation rejects its input or fails.
void start_line(soundtrack_mixer &mixer, const export_plan &plan,
                std::size_t index) {
    const export_line &line = plan.lines.at(index);

    mixer.voice_active = false;
    mixer.voice_clip = engine::media::clip{};
    mixer.voice_filter = engine::media::wall_filter{};
    mixer.voice_mode = engine::media::reverb_send::Dry;
    mixer.voice_position = 0.0;
    mixer.voice_step = 1.0;

    if (!line.voice_path.empty()) {
        try {
            mixer.voice_clip = engine::media::decode(line.voice_path);
        } catch (const std::exception &) {
            throw std::runtime_error("cannot decode voice: " + line.voice_path);
        }

        if (mixer.voice_clip.sample_rate <= 0) {
            throw std::runtime_error("cannot decode voice: " + line.voice_path);
        }

        mixer.voice_active = !mixer.voice_clip.samples.empty();

        mixer.voice_step = static_cast<double>(mixer.voice_clip.sample_rate) /
                           static_cast<double>(export_audio_rate);

        mixer.voice_mode = line.indoor_echo && line.scene.has_value()
                               ? engine::media::reverb_send::Indoor
                               : engine::media::reverb_send::Dry;
    }

    if (line.music_path != mixer.music_path) {
        mixer.music_path = line.music_path;
        mixer.music_active = false;
        mixer.music_clip = engine::media::stereo_clip{};
        mixer.music_position = 0;

        if (!mixer.music_path.empty()) {
            try {
                mixer.music_clip = engine::media::audio_detail::audio_codec::
                    decode_music_stereo(mixer.music_path, export_audio_rate);
            } catch (const std::exception &) {
                throw std::runtime_error("cannot decode music: " +
                                         mixer.music_path);
            }

            mixer.music_gain = engine::media::music_playback_gain(
                line.music_gain, plan.music_volume);

            mixer.music_active = mixer.music_clip.frame_count() > 0U;
        }
    }
}

/// Adds the current voice's interpolated sample to the frame's levels.
/// @param mixer Mixer holding the live channel gains.
/// @param gains Read-only engine::media::voice_gains borrowed for the call.
/// @param reverb Borrowed engine::media::voice_reverb supplied by the caller.
/// @param levels Borrowed engine::media::stereo_frame supplied by the caller.
void mix_voice_frame(soundtrack_mixer &mixer,
                     const engine::media::voice_gains &gains,
                     engine::media::voice_reverb &reverb,
                     engine::media::stereo_frame &levels) {
    if (!mixer.voice_active) {
        return;
    }

    const auto source = static_cast<std::size_t>(mixer.voice_position);

    if (mixer.voice_clip.samples.size() <= source) {
        mixer.voice_active = false;
        return;
    }

    const float first = mixer.voice_clip.samples.at(source);

    const float second = source + 1U < mixer.voice_clip.samples.size()
                             ? mixer.voice_clip.samples.at(source + 1U)
                             : first;

    const auto fraction =
        static_cast<float>(mixer.voice_position - static_cast<double>(source));

    const float value = first + ((second - first) * fraction);

    const float mono_gain = 0.5F * (gains.left + gains.right);

    const float mixed =
        reverb.send(value, mixer.voice_mode, mixer.voice_filter, mono_gain);

    *levels.left += mixed * gains.left;
    *levels.right += mixed * gains.right;
    mixer.voice_position += mixer.voice_step;
}

/// Adds the looping music track's frame to the levels.
/// @param mixer Mixer holding the live channel gains.
/// @param levels Borrowed engine::media::stereo_frame supplied by the caller.
void mix_music_frame(soundtrack_mixer &mixer,
                     engine::media::stereo_frame &levels) {
    if (!mixer.music_active) {
        return;
    }

    const std::size_t music_frames = mixer.music_clip.frame_count();

    *levels.left += mixer.music_clip.samples.at(mixer.music_position * 2U) *
                    mixer.music_gain;

    *levels.right +=
        mixer.music_clip.samples.at((mixer.music_position * 2U) + 1U) *
        mixer.music_gain;

    ++mixer.music_position;

    if (mixer.music_position >= music_frames) {
        mixer.music_position = 0;
    }
}

/// Clamps and converts one block of stereo float to pcm16 for writing.
/// @param mix Read-only std::vector<float> borrowed for the call.
/// @param pcm Caller-owned PCM buffer filled by the call.
/// @param block_samples Count or index used by block samples.
/// @throws std::bad_alloc when allocating state or buffers.
void quantize_block(const std::vector<float> &mix,
                    std::vector<std::int16_t> &pcm, std::size_t block_samples) {
    for (std::size_t index = 0; index < block_samples; ++index) {
        const float clamped = std::clamp(mix.at(index), -1.0F, 1.0F);

        pcm.at(index) =
            static_cast<std::int16_t>(std::lround(clamped * export_pcm_scale));
    }
}

void write_block(std::ofstream &output, const std::vector<std::int16_t> &pcm,
                 std::size_t block_samples, const std::string &pcm_path,
                 bool &write_failed) {
    output.write(
        core::as_chars(pcm.data()),
        static_cast<std::streamsize>(block_samples * sizeof(std::int16_t)));

    if (output) {
        return;
    }

    write_failed = true;

    throw std::runtime_error("cannot write export audio: " + pcm_path);
}

/// Streams block by block so a long script never keeps a whole soundtrack in
/// memory, and reports progress after each block.
/// @param plan Precomputed measurements reused by layout.
/// @param timeline Read-only export_timeline borrowed for the call.
/// @param output Borrowed std::ofstream supplied by the caller.
/// @param write_failed True to enable write failed; false to leave it off.
/// @param progress Borrowed std::atomic<float> supplied by the caller.
/// @param progress_base Scalar value in progress base, in the units of the
/// surrounding layout.
/// @param cancel Read-only std::atomic<bool> borrowed for the call.
/// @throws std::bad_alloc when allocating state or buffers.
mix_status mix_soundtrack(const export_plan &plan,
                          const export_timeline &timeline,
                          std::ofstream &output, bool &write_failed,
                          std::atomic<float> &progress, float progress_base,
                          const std::atomic<bool> &cancel) {
    const auto frames_per_video_frame =
        static_cast<std::size_t>(export_audio_rate / plan.frame_rate);

    const std::size_t total_frames =
        static_cast<std::size_t>(timeline.frame_count) * frames_per_video_frame;

    const engine::media::voice_gains gains = play::compute_voice_gains(
        {0.0F, 0.0F, 0.0F}, {.position = {0.0F, 0.0F, 0.0F}, .yaw = 0.0F},
        plan.voice_volume);

    engine::media::voice_reverb reverb;

    std::vector<float> mix(export_block_frames * 2U, 0.0F);
    std::vector<std::int16_t> pcm(export_block_frames * 2U, 0);

    soundtrack_mixer mixer;

    while (mixer.sample < total_frames) {
        if (cancel.load()) {
            return mix_status::Cancelled;
        }

        const std::size_t block_frames =
            std::min(export_block_frames, total_frames - mixer.sample);

        const std::size_t block_samples = block_frames * 2U;

        std::fill(mix.begin(),
                  mix.begin() + static_cast<std::ptrdiff_t>(block_samples),
                  0.0F);

        for (std::size_t offset = 0; offset < block_frames; ++offset) {
            const std::size_t index = mixer.sample + offset;

            while (mixer.next_line < timeline.lines.size() &&
                   static_cast<std::size_t>(
                       timeline.lines.at(mixer.next_line).start_frame) *
                           frames_per_video_frame <=
                       index) {
                start_line(mixer, plan, mixer.next_line);
                ++mixer.next_line;
            }

            float left = 0.0F;
            float right = 0.0F;

            engine::media::stereo_frame levels{.left = &left, .right = &right};

            mix_voice_frame(mixer, gains, reverb, levels);
            mix_music_frame(mixer, levels);

            reverb.frame(levels);

            mix.at(offset * 2U) = *levels.left;
            mix.at((offset * 2U) + 1U) = *levels.right;
        }

        quantize_block(mix, pcm, block_samples);
        write_block(output, pcm, block_samples, plan.pcm_path, write_failed);

        mixer.sample += block_frames;

        progress.store(progress_base + ((1.0F - progress_base) *
                                        static_cast<float>(mixer.sample) /
                                        static_cast<float>(total_frames)),
                       std::memory_order_relaxed);
    }

    return mix_status::Finished;
}

/// Decodes every voice up front to measure its duration and reports the
/// decode share of preparation progress; false when cancelled before finishing.
/// @param plan Precomputed measurements reused by layout.
/// @param voice_seconds Borrowed std::vector<double> supplied by the caller.
/// @param result Result value propagated to the caller.
/// @param cancel Read-only std::atomic<bool> borrowed for the call.
/// @return True when the operation succeeded; false on refusal or failure.
/// @throws std::runtime_error when the operation rejects its input or fails.
bool measure_voice_durations(const export_plan &plan,
                             std::vector<double> &voice_seconds,
                             audio_result &result,
                             const std::atomic<bool> &cancel) {
    const auto voices_to_decode = static_cast<std::size_t>(
        std::ranges::count_if(plan.lines, [](const export_line &line) {
            return !line.voice_path.empty();
        }));

    if (voices_to_decode == 0U) {
        return true;
    }

    std::size_t decoded_voices = 0;

    for (std::size_t index = 0; index < plan.lines.size(); ++index) {
        if (cancel.load()) {
            result.cancelled = true;
            result.ok = false;
            return false;
        }

        const std::string &path = plan.lines.at(index).voice_path;

        if (path.empty()) {
            continue;
        }

        try {
            const engine::media::clip decoded = engine::media::decode(path);

            if (decoded.sample_rate <= 0) {
                throw std::runtime_error("invalid voice sample rate");
            }

            voice_seconds.at(index) =
                static_cast<double>(decoded.frame_count()) /
                static_cast<double>(decoded.sample_rate);
        } catch (const std::exception &) {
            throw std::runtime_error("cannot decode voice: " + path);
        }

        ++decoded_voices;

        result.progress.store(export_decode_progress_share *
                                  static_cast<float>(decoded_voices) /
                                  static_cast<float>(voices_to_decode),
                              std::memory_order_relaxed);
    }

    return true;
}

void mix_into_pcm(const export_plan &plan, const export_timeline &timeline,
                  std::ofstream &output, bool &write_failed,
                  std::atomic<float> &progress, float progress_base,
                  const std::atomic<bool> &cancel, audio_result &result) {
    const mix_status status = mix_soundtrack(
        plan, timeline, output, write_failed, progress, progress_base, cancel);

    if (status == mix_status::Cancelled) {
        result.cancelled = true;
        result.ok = false;
        return;
    }

    result.progress.store(1.0F, std::memory_order_relaxed);
    output.flush();

    if (!output) {
        result.write_failed = true;
        throw std::runtime_error("cannot write export audio: " + plan.pcm_path);
    }

    result.ok = true;
}
} // namespace

void render_export_audio(const export_plan &plan, audio_result &result,
                         const std::atomic<bool> &cancel) {
    result.timeline = export_timeline{};
    result.ok = false;
    result.cancelled = false;
    result.write_failed = false;
    result.error.clear();
    result.progress.store(0.0F, std::memory_order_relaxed);

    if (cancel.load()) {
        result.cancelled = true;
        return;
    }

    try {
        if (plan.frame_rate <= 0 || export_audio_rate % plan.frame_rate != 0) {
            throw std::runtime_error("unsupported export frame rate: " +
                                     std::to_string(plan.frame_rate));
        }

        std::vector<double> voice_seconds(plan.lines.size(), 0.0);

        const bool has_voices =
            std::ranges::any_of(plan.lines, [](const export_line &line) {
                return !line.voice_path.empty();
            });

        if (!measure_voice_durations(plan, voice_seconds, result, cancel)) {
            return;
        }

        const float progress_base =
            has_voices ? export_decode_progress_share : 0.0F;

        const export_timeline timeline =
            build_export_timeline(plan, voice_seconds);

        result.timeline = timeline;

        std::ofstream output(
            engine::platform::file::file_io::native_path(plan.pcm_path),
            static_cast<std::ios_base::openmode>(
                static_cast<std::uint64_t>(std::ios::binary) |
                static_cast<std::uint64_t>(std::ios::trunc)));

        if (!output) {
            result.write_failed = true;

            throw std::runtime_error("cannot open export audio: " +
                                     plan.pcm_path);
        }

        mix_into_pcm(plan, timeline, output, result.write_failed,
                     result.progress, progress_base, cancel, result);
    } catch (const std::exception &error) {
        result.ok = false;
        result.cancelled = false;
        result.error = error.what();
    }
}
} // namespace manotete::game::video
