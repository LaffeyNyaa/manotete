#ifndef MANOTETE_GAME_VIDEO_SOUNDTRACK_RENDERER_H
#define MANOTETE_GAME_VIDEO_SOUNDTRACK_RENDERER_H

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include "manotete/game/video/timeline.h"

namespace manotete::game::video {
/// Streams the mixed export soundtrack into a temporary PCM file and reports
/// progress while an export job is preparing.
class soundtrack_renderer {
  public:
    soundtrack_renderer(export_plan plan, std::atomic<float> &progress);
    ~soundtrack_renderer();
    soundtrack_renderer(soundtrack_renderer &&) noexcept;
    soundtrack_renderer &operator=(soundtrack_renderer &&) noexcept;
    soundtrack_renderer(const soundtrack_renderer &) = delete;
    soundtrack_renderer &operator=(const soundtrack_renderer &) = delete;

    /// Opens the destination PCM file for binary streaming; false on failure.
    bool open();

    /// Mixes one timeline into the open PCM stream and fills `result`.
    /// @throws std::runtime_error when decoding or writing fails.
    void mix(const export_timeline &timeline, float progress_base,
             const std::atomic<bool> &cancel, audio_result &result);

    /// Decodes voices, builds the timeline, writes the whole soundtrack to
    /// `plan.pcm_path` and fills `result`; observes `cancel`.
    static void render(const export_plan &plan, audio_result &result,
                       const std::atomic<bool> &cancel);

  private:
    static void quantize_block(const std::vector<float> &mix,
                               std::vector<std::int16_t> &pcm,
                               std::size_t block_samples);

    static void write_block(std::ofstream &output,
                            const std::vector<std::int16_t> &pcm,
                            std::size_t block_samples,
                            const std::string &pcm_path, bool &write_failed);

    static mix_status mix_soundtrack(const export_plan &plan,
                                     const export_timeline &timeline,
                                     std::ofstream &output, bool &write_failed,
                                     std::atomic<float> &progress,
                                     float progress_base,
                                     const std::atomic<bool> &cancel);

    static bool measure_voice_durations(const export_plan &plan,
                                        std::vector<double> &voice_seconds,
                                        audio_result &result,
                                        const std::atomic<bool> &cancel);

    static void mix_into_pcm(const export_plan &plan,
                             const export_timeline &timeline,
                             std::ofstream &output, bool &write_failed,
                             std::atomic<float> &progress, float progress_base,
                             const std::atomic<bool> &cancel,
                             audio_result &result);

    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::video

#endif // MANOTETE_GAME_VIDEO_SOUNDTRACK_RENDERER_H
