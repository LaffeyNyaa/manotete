#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "manotete/engine/media/audio.h"
#include "manotete/engine/media/reverb.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/play/voice_rules.h"
#include "manotete/game/video/timeline.h"

namespace manotete::game::video {
namespace {
constexpr int export_audio_rate = 48000;
constexpr std::size_t export_block_frames = 4800U;
constexpr float export_pcm_scale = 32767.0f;

/** The duration pass decodes every voice up front, so it owns a fixed small
    share of the preparation bar and the streaming mix owns the rest. */
constexpr float export_decode_progress_share = 0.30f;

enum class mix_status {
    Finished,
    Cancelled,
};

/** Streams block by block so a long script never keeps a whole soundtrack in
    memory, and reports progress after each block. */
mix_status mix_soundtrack(const export_plan &plan,
                          const export_timeline &timeline,
                          std::ofstream &output, bool &write_failed,
                          std::atomic<float> &progress, float progress_base,
                          const std::atomic<bool> &cancel) {
    const std::size_t frames_per_video_frame =
        static_cast<std::size_t>(export_audio_rate / plan.frame_rate);

    const std::size_t total_frames =
        static_cast<std::size_t>(timeline.frame_count) * frames_per_video_frame;

    const engine::media::voice_gains gains = play::compute_voice_gains(
        {0.0f, 0.0f, 0.0f}, {.position = {0.0f, 0.0f, 0.0f}, .yaw = 0.0f},

        plan.voice_volume);

    engine::media::voice_reverb reverb;

    std::vector<float> mix(export_block_frames * 2U, 0.0f);
    std::vector<std::int16_t> pcm(export_block_frames * 2U, 0);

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
    float music_gain = 0.0f;
    std::size_t music_position = 0;
    bool music_active = false;

    const auto start_line = [&](std::size_t index) {
        const export_line &line = plan.lines[index];

        voice_active = false;
        voice_clip = engine::media::clip{};
        voice_filter = engine::media::wall_filter{};
        voice_mode = engine::media::reverb_send::Dry;
        voice_position = 0.0;
        voice_step = 1.0;

        if (!line.voice_path.empty()) {
            try {
                voice_clip = engine::media::decode(line.voice_path);
            } catch (const std::exception &) {
                throw std::runtime_error("cannot decode voice: " +
                                         line.voice_path);
            }

            if (voice_clip.sample_rate <= 0) {
                throw std::runtime_error("cannot decode voice: " +
                                         line.voice_path);
            }

            voice_active = !voice_clip.samples.empty();

            voice_step = static_cast<double>(voice_clip.sample_rate) /
                         static_cast<double>(export_audio_rate);

            voice_mode = line.indoor_echo && line.scene >= 0
                             ? engine::media::reverb_send::Indoor
                             : engine::media::reverb_send::Dry;
        }

        if (line.music_path != music_path) {
            music_path = line.music_path;
            music_active = false;
            music_clip = engine::media::stereo_clip{};
            music_position = 0;

            if (!music_path.empty()) {
                try {
                    music_clip = engine::media::decode_ogg_stereo(
                        music_path, export_audio_rate);
                } catch (const std::exception &) {
                    throw std::runtime_error("cannot decode music: " +
                                             music_path);
                }

                music_gain = engine::media::music_playback_gain(
                    line.music_gain, plan.music_volume);

                music_active = music_clip.frame_count() > 0U;
            }
        }
    };

    while (sample < total_frames) {
        if (cancel.load()) {
            return mix_status::Cancelled;
        }

        const std::size_t block_frames =
            std::min(export_block_frames, total_frames - sample);

        const std::size_t block_samples = block_frames * 2U;

        std::fill(mix.begin(),
                  mix.begin() + static_cast<std::ptrdiff_t>(block_samples),
                  0.0f);

        for (std::size_t offset = 0; offset < block_frames; ++offset) {
            const std::size_t index = sample + offset;

            while (next_line < timeline.lines.size() &&
                   static_cast<std::size_t>(
                       timeline.lines[next_line].start_frame) *
                           frames_per_video_frame <=
                       index) {
                start_line(next_line);
                ++next_line;
            }

            float left = 0.0f;
            float right = 0.0f;

            if (voice_active) {
                const std::size_t source =
                    static_cast<std::size_t>(voice_position);

                if (source < voice_clip.samples.size()) {
                    const float first = voice_clip.samples[source];

                    const float second = source + 1U < voice_clip.samples.size()
                                             ? voice_clip.samples[source + 1U]
                                             : first;

                    const float fraction = static_cast<float>(
                        voice_position - static_cast<double>(source));

                    const float value = first + (second - first) * fraction;

                    const float mono_gain = 0.5f * (gains.left + gains.right);

                    const float mixed =
                        reverb.send(value, voice_mode, voice_filter, mono_gain);

                    left += mixed * gains.left;
                    right += mixed * gains.right;
                    voice_position += voice_step;
                } else {
                    voice_active = false;
                }
            }

            if (music_active) {
                const std::size_t music_frames = music_clip.frame_count();

                left += music_clip.samples[music_position * 2U] * music_gain;

                right +=
                    music_clip.samples[music_position * 2U + 1U] * music_gain;

                ++music_position;

                if (music_position >= music_frames) {
                    music_position = 0;
                }
            }

            reverb.frame({left, right});

            mix[offset * 2U] = left;
            mix[offset * 2U + 1U] = right;
        }

        for (std::size_t index = 0; index < block_samples; ++index) {
            const float clamped = std::clamp(mix[index], -1.0f, 1.0f);

            pcm[index] = static_cast<std::int16_t>(
                std::lround(clamped * export_pcm_scale));
        }

        output.write(
            reinterpret_cast<const char *>(pcm.data()),
            static_cast<std::streamsize>(block_samples * sizeof(std::int16_t)));

        if (!output) {
            write_failed = true;

            throw std::runtime_error("cannot write export audio: " +
                                     plan.pcm_path);
        }

        sample += block_frames;

        progress.store(progress_base + (1.0f - progress_base) *
                                           static_cast<float>(sample) /
                                           static_cast<float>(total_frames),
                       std::memory_order_relaxed);
    }

    return mix_status::Finished;
}
} // namespace

void render_export_audio(const export_plan &plan, audio_result &result,
                         const std::atomic<bool> &cancel) {
    result.timeline = export_timeline{};
    result.ok = false;
    result.cancelled = false;
    result.write_failed = false;
    result.error.clear();
    result.progress.store(0.0f, std::memory_order_relaxed);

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

        const std::size_t voices_to_decode = static_cast<std::size_t>(
            std::ranges::count_if(plan.lines, [](const export_line &line) {
                return !line.voice_path.empty();
            }));

        float progress_base = 0.0f;

        if (voices_to_decode > 0U) {
            progress_base = export_decode_progress_share;
            std::size_t decoded_voices = 0;

            for (std::size_t index = 0; index < plan.lines.size(); ++index) {
                if (cancel.load()) {
                    result.cancelled = true;
                    result.ok = false;
                    return;
                }

                const std::string &path = plan.lines[index].voice_path;

                if (path.empty()) {
                    continue;
                }

                try {
                    const engine::media::clip decoded =
                        engine::media::decode(path);

                    if (decoded.sample_rate <= 0) {
                        throw std::runtime_error("invalid voice sample rate");
                    }

                    voice_seconds[index] =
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
        }

        const export_timeline timeline =
            build_export_timeline(plan, voice_seconds);

        result.timeline = timeline;

        std::ofstream output(engine::platform::file::native_path(plan.pcm_path),
                             static_cast<std::ios_base::openmode>(
                                 static_cast<std::uint64_t>(std::ios::binary) |
                                 static_cast<std::uint64_t>(std::ios::trunc)));

        if (!output) {
            result.write_failed = true;

            throw std::runtime_error("cannot open export audio: " +
                                     plan.pcm_path);
        }

        const mix_status status =
            mix_soundtrack(plan, timeline, output, result.write_failed,
                           result.progress, progress_base, cancel);

        if (status == mix_status::Cancelled) {
            result.cancelled = true;
            result.ok = false;
            return;
        }

        result.progress.store(1.0f, std::memory_order_relaxed);

        output.flush();

        if (!output) {
            result.write_failed = true;

            throw std::runtime_error("cannot write export audio: " +
                                     plan.pcm_path);
        }

        result.ok = true;
    } catch (const std::exception &error) {
        result.ok = false;
        result.cancelled = false;
        result.error = error.what();
    }
}
} // namespace manotete::game::video
