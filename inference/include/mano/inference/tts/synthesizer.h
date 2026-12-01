#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace mano::inference {
namespace gpu {
class device;
}
} // namespace mano::inference

namespace mano::inference::tts {

/** Sampling parameters read from the backbone metadata. */
struct sampling_config {
    float temperature;
    std::int32_t top_k;
    float top_p;
    float penalty_repeat;
};

/** Result of one synthesis call. */
struct synthesis {
    std::vector<float> samples;
    bool completed = false;
};

/**
 * Speech synthesis pipeline backed by Qwen3-TTS. Loads the backbone and the
 * mmproj archive, encodes speaker voice prints from WAV samples and turns
 * text into PCM through codec token generation and a code to waveform
 * decoder. Construction throws std::runtime_error when loading fails.
 */
class synthesizer {
  public:
    synthesizer(const std::string &backbone_path,
                const std::string &mmproj_path);

    ~synthesizer();

    synthesizer(const synthesizer &) = delete;
    synthesizer &operator=(const synthesizer &) = delete;

    /** Sample rate of the produced PCM, always 24000 Hz. */
    std::int32_t sample_rate() const;

    /** Encodes RIFF/WAVE PCM16 mono data into a 1024 float voice print. */
    std::vector<float> encode_speaker(std::span<const std::byte> wav);

    /**
     * Synthesizes one utterance. Generation stops after frame_limit acoustic
     * frames, never beyond the built-in maximum; completed reports an end of
     * sequence ending.
     */
    synthesis synthesize(std::string_view text, std::string_view language,
                         std::span<const float> speaker, std::uint32_t seed,
                         std::uint32_t frame_limit,
                         const std::function<bool()> &cancelled);

    /**
     * Synthesizes one utterance like synthesize but hands every decoded PCM
     * chunk to `on_chunk` as soon as it is available, together with its frame
     * count and sample rate. Chunks arrive in playback order and never
     * overlap. completed reports an end of sequence ending.
     */
    bool synthesize_stream(std::string_view text, std::string_view language,
                           std::span<const float> speaker, std::uint32_t seed,
                           std::uint32_t frame_limit,
                           const std::function<bool()> &cancelled,
                           const std::function<void(const float *, std::size_t,
                                                    std::int32_t)> &on_chunk);

    /** Test helper: prompt forward pass logits over the full vocabulary. */
    std::vector<float> prompt_logits(std::string_view text,
                                     std::string_view language,
                                     std::span<const float> speaker);

    /** Test helper: reproduce the waveform of fixed code tokens. */
    std::vector<float> forced_audio(std::string_view text,
                                    std::string_view language,
                                    std::span<const float> speaker,
                                    const std::int32_t *codes,
                                    std::size_t frame_count);

    std::int32_t vocab_size() const;

    /** Makes the pipeline resident on the device, which must outlive it. */
    bool gpu_attach(gpu::device &device, std::size_t budget_bytes);

    void gpu_detach();

  private:
    struct impl;

    std::unique_ptr<impl> impl_;
};

} // namespace mano::inference::tts
