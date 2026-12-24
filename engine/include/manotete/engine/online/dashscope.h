#ifndef MANOTETE_ENGINE_ONLINE_DASHSCOPE_H
#define MANOTETE_ENGINE_ONLINE_DASHSCOPE_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/core/term.h"
#include "manotete/engine/online/http.h"
#include "manotete/engine/online/online_providers.h"
#include "manotete/engine/online/translation.h"

namespace manotete::engine::online {
/// One enrolled voice known to the voice customization service.
struct dashscope_voice_entry {
    std::string voice_id;
    std::string target_model;
    std::string status;
};

/// One speech synthesis request: whose key, which model and voice, the text,
/// and the two optional overrides. All six are plain strings handed in this
/// order, so a swapped pair is a well-formed request that synthesizes the wrong
/// utterance or speaks another character's line.
struct dashscope_speech {
    std::string api_key;
    std::string model;
    std::string text;
    std::string voice;
    std::string language_hint;
    std::string instruction;
};

/// What an enrollment writes into the voice list: the model the voice will
/// speak with, and the prefix that groups a character's voices.
struct voice_enrollment {
    std::string target_model;
    std::string prefix;
};

inline constexpr std::string_view dashscope_tts_flash_model_id =
    "cosyvoice-v3.5-flash";

inline constexpr std::string_view dashscope_tts_alt_model_id =
    "qwen-audio-3.1-tts-plus";

inline constexpr std::string_view dashscope_tts_alt_flash_model_id =
    "qwen-audio-3.1-tts-flash";

inline constexpr std::string_view dashscope_mt_flash_model_id = "qwen-mt-flash";

inline constexpr std::string_view dashscope_mt_lite_model_id = "qwen-mt-lite";

/// Speech model ids in dropdown order: each family's default before its fast
/// variant, so the default model comes first.
inline constexpr std::array<std::string_view, 4> dashscope_tts_model_ids = {
    dashscope_tts_model_id,
    dashscope_tts_flash_model_id,
    dashscope_tts_alt_model_id,
    dashscope_tts_alt_flash_model_id,
};

/// Translation model ids in dropdown order, the default model first.
inline constexpr std::array<std::string_view, 3> dashscope_mt_model_ids = {
    dashscope_mt_model_id,
    dashscope_mt_flash_model_id,
    dashscope_mt_lite_model_id,
};

/// Speech language codes DashScope accepts as `input.language_hints`; a code
/// outside this set must be omitted so the service detects the language
/// itself.
inline constexpr std::array<std::string_view, 16> dashscope_tts_language_hints =
    {
        "zh", "en", "fr", "de", "ja", "ko", "ru",  "pt",
        "es", "it", "th", "id", "vi", "ms", "fil", "ar",
};

/// The stored key paired with the provider it belongs to. Bundling the two is
/// the point: a reversed pair resolves some other vendor's environment variable
/// and hands a live key to the wrong service rather than failing. Both members
/// are only ever compared and copied here, so a sliced view stays correct.
struct api_key_source {
    std::string_view provider;
    std::string_view key;
};

/// Returns the stored key, falling back to the provider's default environment
/// variable when the stored key is empty. An empty provider counts as the
/// default vendor, so the environment variable is still consulted.
/// @throws std::bad_alloc when a container or string grows.
std::string resolve_api_key(const api_key_source &source);

/// Builds the SSE speech request; `speech.language_hint` becomes
/// `input.language_hints` only when it is a supported speech code, so an
/// untranslated utterance lets the service detect the language itself.
/// `speech.instruction` becomes `input.instruction`, the natural-language
/// prompt every CosyVoice 3.5 and Qwen-Audio-TTS voice accepts; empty leaves
/// the service's own delivery unchanged.
/// @throws nlohmann::json::exception on failure.
http_request dashscope_tts_request(const dashscope_speech &speech);

/// Client for the online speech synthesis, translation and voice enrollment
/// services.
class dashscope_client {
  public:
    dashscope_client();

    ~dashscope_client();
    dashscope_client(const dashscope_client &) = delete;
    dashscope_client &operator=(const dashscope_client &) = delete;
    dashscope_client(dashscope_client &&) = delete;
    dashscope_client &operator=(dashscope_client &&) = delete;

    /// Streams speech synthesis and hands every decoded PCM chunk to
    /// `on_chunk`. `language_hint` is only ever a translated target's code;
    /// empty or unsupported leaves detection to the service. `instruction`
    /// carries the delivery prompt, or empty for the voice's default. Returns
    /// false when cancelled, on failure or when no audio arrived; never
    /// throws.
    bool tts_stream(const dashscope_speech &speech,
                    const std::function<bool()> &cancelled,
                    const std::function<void(const std::int16_t *, std::size_t,
                                             std::uint32_t)> &on_chunk) const;

    /// The loose string-argument form of `tts_stream` kept for callers outside
    /// this module; prefer the bundled form so no field can slip into another.
    /// @throws std::bad_alloc when a container or string grows.
    bool tts_stream(const std::string &api_key, const std::string &model,
                    const std::string &text, const std::string &voice,
                    const std::string &language_hint,
                    const std::string &instruction,
                    const std::function<bool()> &cancelled,
                    const std::function<void(const std::int16_t *, std::size_t,
                                             std::uint32_t)> &on_chunk) const;

    /// Translates text with optional glossary terms; returns false when
    /// cancelled or on failure; never throws.
    bool translate(const translation_call &call, const core::term *terms,
                   std::size_t term_count,
                   const std::function<bool()> &cancelled,
                   std::string &out_text) const;

    /// Enrolls a voice from WAV sample bytes and returns its id; throws
    /// std::runtime_error on failure.
    /// @throws std::runtime_error, nlohmann::json::exception, or std::bad_alloc
    /// on failure.
    [[nodiscard]] std::string voice_create(const std::string &api_key,
                                           const voice_enrollment &enrollment,
                                           std::string_view wav_bytes) const;

    /// Lists every enrolled voice matching the prefix; throws
    /// std::runtime_error on failure. The prefix is a view because the caller
    /// owns the text it filters by.
    /// @throws std::runtime_error, nlohmann::json::exception, or std::bad_alloc
    /// on failure.
    [[nodiscard]] std::vector<dashscope_voice_entry>
    voice_list(const std::string &api_key, std::string_view prefix) const;

    /// Deletes an enrolled voice; throws std::runtime_error on failure.
    /// @throws nlohmann::json::exception or std::bad_alloc on failure.
    void voice_delete(const std::string &api_key,
                      std::string_view voice_id) const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::online

#endif // MANOTETE_ENGINE_ONLINE_DASHSCOPE_H
