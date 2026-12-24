#ifndef MANOTETE_GAME_ASSETS_VOICE_H
#define MANOTETE_GAME_ASSETS_VOICE_H

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "manotete/game/data/model.h"

namespace manotete::game::assets {
enum class voice_state : std::uint8_t { Loading = 0, Ready, Failed };

/// Which model the loader thread is bringing up; Speech while it runs no
/// local load, because only translation still has one.
enum class voice_phase : std::uint8_t { Speech = 0, Translation };

/// The stage an utterance has reached on the worker thread.
enum class voice_status : std::uint8_t { Clear = 0, Translating, Synthesizing };

/// One streamed piece of an utterance; the closing piece carries no samples.
struct voice_chunk {
    std::uint32_t speaker = 0;
    std::int32_t scene = 0;
    std::uint32_t utterance = 0;
    std::uint32_t sample_rate = 0;
    std::uint32_t frame_count = 0;
    bool last = false;
    std::vector<std::int16_t> samples;
};

/// A stage change of one utterance, reported as the worker reaches it.
struct voice_status_event {
    std::uint32_t speaker = 0;
    std::int32_t scene = 0;
    voice_status status = voice_status::Clear;
};

struct voice_online_config {
    std::string tts_provider;
    std::string tts_key;
    std::string tts_model;
    std::string mt_provider;
    std::string mt_key;
    std::string mt_model;
};

struct voice_backend {
    bool tts_online = false;
    bool mt_online = false;
    voice_online_config online;
};

/// One utterance handed to the pipeline. A struct because the request is a run
/// of same-typed strings the compiler cannot keep in order for the caller.
struct voice_submission {
    std::uint32_t speaker = 0;
    std::int32_t scene = 0;
    std::string text;
    std::string speaker_path;
    std::string language;
    std::string target_language;
    std::string reference_id;
    std::span<const data::term> terms;
    data::tts_tone tone = data::tts_tone::Default;

    /// The id the caller already reserved for this line; zero lets the queue
    /// assign one. A script pins its reserved-range id so a client exempts the
    /// synthesized voice the same way it exempts the line's recorded one.
    std::uint32_t utterance = 0;
};

/// Synthesizes utterances on a background thread.
class voice {
  public:
    voice();

    ~voice();
    voice(const voice &) = delete;
    voice &operator=(const voice &) = delete;
    voice(voice &&) = delete;
    voice &operator=(voice &&) = delete;

    /// Starts the pipeline; `translation` enables the translation stage.
    /// Does nothing once loading has started or has been stopped.
    /// @throws std::bad_alloc or std::runtime_error when starting the pipeline
    /// allocates or opens a worker.
    void start(bool translation, const voice_backend &backend);

    /// Cancels loading and stops synthesizing. The threads stay alive until
    /// they notice, so destructing the object still waits for them.
    void stop();

    [[nodiscard]] voice_state state() const;
    [[nodiscard]] voice_phase phase() const;

    /// Enqueues an utterance and returns the id the queue assigned; zero when
    /// nothing was queued, which is also the id a recording stores for a text
    /// that was never synthesized. The submission's `target_language`
    /// translates the text with its glossary `terms` first. Its `tone` only
    /// reaches an online model that accepts a delivery prompt.
    /// @throws std::bad_alloc when queueing the submission allocates.
    std::uint32_t enqueue(const voice_submission &submission);

    /// Queues the online clone registration of `speaker_path` before anyone
    /// speaks; Fish skips sample preparation. Utterances always go first.
    void prepare(const std::string &speaker_path);

    /// The clone registrations still queued or running.
    [[nodiscard]] std::size_t prepare_pending() const;

    /// Whether sample preparation is unnecessary or settled, so room loading
    /// does not wait for it.
    [[nodiscard]] bool prepared(const std::string &speaker_path) const;

    /// Why the last clone failed, in the service's own words; the loading
    /// screen shows it because an exhausted quota looks slow.
    [[nodiscard]] std::string failure() const;

    /// How many samples failed to prepare since this object was created.
    [[nodiscard]] std::size_t failure_count() const;

    /// Takes the next streamed piece of an utterance the worker produced.
    bool poll(voice_chunk &out);

    /// Takes the next stage change the worker reported, if any.
    bool poll_status(voice_status_event &out);

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::assets

#endif // MANOTETE_GAME_ASSETS_VOICE_H
