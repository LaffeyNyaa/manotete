#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "mano/engine/inference/bridge.h"

#include "mano/engine/online/http.h"

namespace mano::engine::online {

/** One enrolled voice known to the voice customization service. */
struct dashscope_voice_entry {
    std::string voice_id;
    std::string target_model;
    std::string status;
};

/** Provider id of the default online speech vendor. */
inline constexpr std::string_view dashscope_provider_id =
    "dashscope-cn-beijing";

/** Default model of the online speech service. */
inline constexpr std::string_view dashscope_tts_model_id =
    "cosyvoice-v3.5-plus";

/** Fast model of the online speech service. */
inline constexpr std::string_view dashscope_tts_flash_model_id =
    "cosyvoice-v3.5-flash";

/** Alternative model of the online speech service. */
inline constexpr std::string_view dashscope_tts_alt_model_id =
    "qwen-audio-3.1-tts-plus";

/** Fast alternative model of the online speech service. */
inline constexpr std::string_view dashscope_tts_alt_flash_model_id =
    "qwen-audio-3.1-tts-flash";

/** Model of the online translation service. */
inline constexpr std::string_view dashscope_mt_model_id = "qwen-mt-plus";

/** Fast model of the online translation service. */
inline constexpr std::string_view dashscope_mt_flash_model_id = "qwen-mt-flash";

/** Lite model of the online translation service. */
inline constexpr std::string_view dashscope_mt_lite_model_id = "qwen-mt-lite";

/** Speech model ids in dropdown order: each family's default before its fast
    variant, so the default model comes first. */
inline constexpr std::array<std::string_view, 4> dashscope_tts_model_ids = {
    dashscope_tts_model_id, dashscope_tts_flash_model_id,
    dashscope_tts_alt_model_id, dashscope_tts_alt_flash_model_id};

/** Translation model ids in dropdown order, the default model first. */
inline constexpr std::array<std::string_view, 3> dashscope_mt_model_ids = {
    dashscope_mt_model_id, dashscope_mt_flash_model_id,
    dashscope_mt_lite_model_id};

/** Speech language codes DashScope accepts as `input.language_hints`; a code
    outside this set must be omitted so the service detects the language
    itself. */
inline constexpr std::array<std::string_view, 16> dashscope_tts_language_hints =

    {"zh", "en", "fr", "de", "ja", "ko", "ru",  "pt",
     "es", "it", "th", "id", "vi", "ms", "fil", "ar"};

/** Returns the stored key, falling back to the provider's default environment
    variable when the stored key is empty. An empty provider counts as the
    default vendor, so the environment variable is still consulted. */
std::string resolve_api_key(const std::string &provider,
                            const std::string &key);

/** Builds the SSE speech request; `language_hint` becomes
    `input.language_hints` only when it is a supported speech code, so an
    untranslated utterance lets the service detect the language itself.
    `instruction` becomes `input.instruction`, the natural-language delivery
    prompt every CosyVoice 3.5 and Qwen-Audio-TTS voice accepts; empty leaves
    the service's own delivery unchanged. */
http_request dashscope_tts_request(const std::string &api_key,
                                   const std::string &model,
                                   const std::string &text,
                                   const std::string &voice,
                                   const std::string &language_hint,
                                   const std::string &instruction);

/** Client for the online speech synthesis, translation and voice enrollment
    services. */
class dashscope_client {
  public:
    dashscope_client();

    ~dashscope_client();
    dashscope_client(const dashscope_client &) = delete;
    dashscope_client &operator=(const dashscope_client &) = delete;

    /** Streams speech synthesis and hands every decoded PCM chunk to
        `on_chunk`. `language_hint` is only ever a translated target's code;
        empty or unsupported leaves detection to the service. `instruction`
        carries the delivery prompt, or empty for the voice's default. Returns
        false when cancelled, on failure or when no audio arrived; never
        throws. */
    bool tts_stream(const std::string &api_key, const std::string &model,
                    const std::string &text, const std::string &voice,
                    const std::string &language_hint,
                    const std::string &instruction,
                    const std::function<bool()> &cancelled,
                    const std::function<void(const std::int16_t *, std::size_t,
                                             std::uint32_t)> &on_chunk) const;

    /** Translates text with optional glossary terms; returns false when
        cancelled or on failure; never throws. */
    bool translate(const std::string &api_key, const std::string &model,
                   const std::string &text, const std::string &target_language,
                   const engine::inference::term *terms, std::size_t term_count,
                   const std::function<bool()> &cancelled,
                   std::string &out_text) const;

    /** Enrolls a voice from WAV sample bytes and returns its id; throws
        std::runtime_error on failure. */
    std::string voice_create(const std::string &api_key,
                             const std::string &target_model,
                             const std::string &prefix,
                             std::string_view wav_bytes) const;

    /** Lists every enrolled voice matching the prefix; throws
        std::runtime_error on failure. */
    std::vector<dashscope_voice_entry>
    voice_list(const std::string &api_key, const std::string &prefix) const;

    /** Deletes an enrolled voice; throws std::runtime_error on failure. */
    void voice_delete(const std::string &api_key,
                      const std::string &voice_id) const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};

} // namespace mano::engine::online
