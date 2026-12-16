#ifndef MANOTETE_GAME_VIDEO_EXPORT_JOB_H
#define MANOTETE_GAME_VIDEO_EXPORT_JOB_H

#include <cstdint>
#include <memory>
#include <string>

namespace manotete::game::core {
struct state;
}

namespace manotete::game::video {
/** Why an export stopped; the editor maps this to localized text. */
enum class export_error : std::uint8_t {
    None,
    Empty,
    EncoderUnavailable,
    AudioFailed,
    EncodeFailed,
};

/** How far the background export has progressed. */
enum class export_phase : std::uint8_t {
    Idle,
    Preparing,
    Rendering,
    Finishing,
    Done,
    Failed,
    Cancelled,
};

/** One background export of the script editor's script: the same preview
    renders offscreen at a fixed rate while audio and encoding run on worker
    threads, so the editor stays responsive and the user can cancel anytime. */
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
    export_job(export_job &&) = delete;
    export_job &operator=(export_job &&) = delete;

    /** Snapshot the script data and start the audio worker and the offscreen
        preview; call once when the user confirms the settings. */
    void start(core::state &game, const settings &chosen);

    /** Advances preparation, renders a bounded number of offscreen frames and
        polls the encoder; call every frame while the job is alive. */
    export_phase update(core::state &game);

    /** Requests cancellation; updates stop the capture at once and join the
    workers once their current block lets go, so a decode never stalls the UI.
  */
    void cancel();

    [[nodiscard]] export_phase phase() const;

    /** 0 to 1 while rendering and finishing. */
    [[nodiscard]] float progress() const;

    /** Fraction of the soundtrack preparation completed, 0 to 1; the progress
        dialog reads it while the job prepares and it stays 1 afterwards. */
    [[nodiscard]] float audio_progress() const;

    [[nodiscard]] const settings &chosen() const;
    [[nodiscard]] export_error error() const;

    /** The output path the failure belongs to; empty until `start`. */
    [[nodiscard]] const std::string &error_path() const;

    /** Worker detail recorded with the failure, empty when the reason has no
        platform text to add. */
    [[nodiscard]] const std::string &error_detail() const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::video

#endif // MANOTETE_GAME_VIDEO_EXPORT_JOB_H
