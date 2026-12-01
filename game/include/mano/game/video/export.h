#pragma once

#include <cstdint>
#include <memory>
#include <string>

namespace mano::game::core {
struct state;
}

namespace mano::game::video {

/** Why an export stopped; the editor maps this to localized text. */
enum class export_error {
    None,
    Empty,
    EncoderUnavailable,
    AudioFailed,
    EncodeFailed,
};

/** How far the background export has progressed. */
enum class export_phase {
    Idle,
    Preparing,
    Rendering,
    Finishing,
    Done,
    Failed,
    Cancelled,
};

/** One background export of the script editor's whole script: it renders the
    same preview offscreen at a fixed frame rate, mixes voice and music on a
    worker thread, and hands both to the platform encoder on another worker
    thread. The main thread only renders and polls, so the UI stays responsive
    and cancellation works at any point. */
class export_job {
  public:
    struct settings {
        /** Either a filesystem path or an Android content URI. */
        std::string path;

        int width = 1280;
        int height = 720;
        int frame_rate = 30;
    };

    /** Whether this platform can encode an MP4. */
    static bool supported();

    export_job();
    ~export_job();

    export_job(const export_job &) = delete;
    export_job &operator=(const export_job &) = delete;

    /** Snapshot the script data and start the audio worker and the offscreen
        preview; call once when the user confirms the settings. */
    void start(core::state &game, const settings &chosen);

    /** Advances preparation, renders a bounded number of offscreen frames and
        polls the encoder; call every frame while the job is alive. */
    export_phase update(core::state &game);

    /** Requests cancellation; the next `update` joins the workers and removes
        the partial file. */
    void cancel();

    export_phase phase() const;

    /** 0 to 1 while rendering and finishing. */
    float progress() const;

    /** Fraction of the soundtrack preparation completed, 0 to 1; the progress
        dialog reads it while the job prepares and it stays 1 afterwards. */
    float audio_progress() const;

    const settings &chosen() const;
    export_error error() const;

    /** The output path the failure belongs to; empty until `start`. */
    const std::string &error_path() const;

    /** Worker detail recorded with the failure, empty when the reason has no
        platform text to add. */
    const std::string &error_detail() const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};

} // namespace mano::game::video
