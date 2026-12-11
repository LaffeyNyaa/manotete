#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "manotete/engine/core/sha256.h"
#include "manotete/engine/core/term.h"

namespace manotete::engine::inference {
using term = core::term;

/** One text-to-speech request: the words, the language to speak them in and
    the voice sample of the reference speaker to clone. */
struct speech_request {
    std::string text;
    std::string language;
    std::string speaker_path;
};

/** Speech synthesis and translation backed by the shared inference library. */
class bridge {
  public:
    /** Reports whether the shared library and its model files are present. */
    static bool available();

    /** Reports whether the shared library and the translation model are
        present, independently of the speech models. */
    static bool translation_available();

    /** Opens a session hosting only the translation model, for when speech is
        produced by an online service. Throws when the module or the translation
        model is missing or the session cannot be created. */
    static std::unique_ptr<bridge>
    translation_only(const std::function<bool()> &cancelled);

    /** Throws std::runtime_error when the library cannot be loaded or the
        models are missing. */
    bridge();

    ~bridge();
    bridge(const bridge &) = delete;
    bridge &operator=(const bridge &) = delete;

    /** Loads the speech synthesis models; returns false when cancelled or on
        failure. */
    bool load_model(const std::function<bool()> &cancelled);

    /** Loads the translation model; returns false when cancelled or on
        failure. */
    bool load_translation(const std::function<bool()> &cancelled);

    bool translation_ready() const;

    /** Synthesizes speech and hands every decoded chunk to `on_chunk` as soon
        as it is available, together with its frame count and sample rate.
        Chunks arrive in playback order and never overlap. Returns false when
        cancelled, on failure or when the result is incomplete. */
    bool synthesize_stream(const speech_request &request,
                           const std::function<bool()> &cancelled,
                           const std::function<void(const float *, std::size_t,
                                                    std::int32_t)> &on_chunk);

    /** Encodes the voice sample at `speaker_path` into the module's voice print
        cache without producing audio, so a later synthesis of the same sample
        skips the encoding. Returns false when the module cannot do it, when
        cancelled or on failure. */
    bool prepare_speaker(const std::string &speaker_path,
                         const std::function<bool()> &cancelled);

    /** Whether the module can hand voice prints over and take them back; false
        for an older module, which only encodes them itself. */
    bool voice_print_transferable() const;

    /** Reads the voice print of the sample at `speaker_path` so it can be kept
        outside the module. Returns false when the module cannot do it, when
        cancelled or on failure. */
    bool extract_speaker(const std::string &speaker_path,
                         const std::function<bool()> &cancelled,
                         std::vector<float> &out_voice_print);

    /** Hands the module a voice print already computed for the sample at
        `speaker_path`, so a later synthesis of that sample skips the encoder.
        Returns false when the module cannot do it or rejects the print. */
    bool inject_speaker(const std::string &speaker_path,
                        const std::vector<float> &voice_print);

    /** The digest of the exact sample bytes fed to the voice print encoder, or
        nullopt when the sample cannot be read. */
    std::optional<core::sha256_digest>
    speaker_digest(const std::string &speaker_path);

    /** The digest of the model the voice prints come from, or nullopt when the
        model file cannot be read. */
    std::optional<core::sha256_digest> model_digest();

    /** Translates text using the glossary terms; returns false when cancelled
        or on failure. */
    bool translate(const std::string &text, const std::string &target_language,
                   const term *terms, std::size_t term_count,
                   const std::function<bool()> &cancelled,
                   std::string &out_text);

  private:
    struct impl;

    /** Adopts a session this class opened itself. Private because a public
        signature taking the state would hand `impl` out through the header. */
    explicit bridge(std::unique_ptr<impl> state);

    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::inference
