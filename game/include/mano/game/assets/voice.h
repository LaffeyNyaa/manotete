#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "mano/game/data/model.h"

namespace mano::game::assets {

enum class voice_state { Loading = 0, Ready, Failed };

/** Which model the loader thread is currently bringing up. */
enum class voice_phase { Speech = 0, Translation };

/** The stage an utterance has reached on the worker thread. */
enum class voice_status { Clear = 0, Translating, Synthesizing };

/** One streamed piece of an utterance; the closing piece carries no samples. */
struct voice_chunk {
    std::uint32_t speaker = 0;
    std::int32_t scene = 0;
    std::uint32_t utterance = 0;
    std::uint32_t sample_rate = 0;
    std::uint32_t frame_count = 0;
    bool last = false;
    std::vector<std::int16_t> samples;
};

/** A stage change of one utterance, reported as the worker reaches it. */
struct voice_status_event {
    std::uint32_t speaker = 0;
    std::int32_t scene = 0;
    voice_status status = voice_status::Clear;
};

/** Credentials of the online speech services. */
struct voice_online_config {
    std::string tts_key;
    std::string tts_model;
    std::string mt_key;
    std::string mt_model;
};

/** Which backend serves each stage of the voice pipeline. */
struct voice_backend {
    bool tts_online = false;
    bool mt_online = false;
    voice_online_config online;
};

/** Synthesizes utterances on a background thread. */
class voice {
  public:
    /** Keeps the computed voice prints in the cache directory below
        `user_dir`. */
    explicit voice(const std::string &user_dir);

    ~voice();
    voice(const voice &) = delete;
    voice &operator=(const voice &) = delete;

    /** Starts the pipeline; `translation` enables the translation stage.
        Does nothing once loading has started or has been stopped. */
    void start(bool translation, const voice_backend &backend);

    /** Cancels loading and stops synthesizing. The threads stay alive until
        they notice, so destructing the object still waits for them. */
    void stop();

    voice_state state() const;
    voice_phase phase() const;

    /** Enqueues an utterance for synthesis in `language`. When
       `target_language` is set, the text is translated into it with the given
       glossary terms first. */
    void enqueue(std::uint32_t speaker, std::int32_t scene,
                 const std::string &text, const std::string &speaker_path,
                 const std::string &language,
                 const std::string &target_language, const data::term *terms,
                 std::size_t term_count);

    /** Queues the voice sample at `speaker_path` for a voice print computed
        before anybody speaks from it. A print already on disk is read instead
        of computed. Utterances always go first. */
    void prepare(const std::string &speaker_path);

    /** The voice print computations still queued or running. */
    std::size_t prepare_pending() const;

    /** Whether the worker is done chasing the voice print of `speaker_path`:
        the module has it, or getting it failed and waiting further helps no
        one. */
    bool prepared(const std::string &speaker_path) const;

    /** Why the last voice print or clone failed, in the service's own words,
        or empty when that failure carries no reason. The loading screen shows
        it, because an exhausted quota otherwise looks like a slow machine. */
    std::string failure() const;

    /** How many samples failed to prepare since this object was created. */
    std::size_t failure_count() const;

    /** Takes the next streamed piece of an utterance the worker produced. */
    bool poll(voice_chunk &out);

    /** Takes the next stage change the worker reported, if any. */
    bool poll_status(voice_status_event &out);

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};

} // namespace mano::game::assets
