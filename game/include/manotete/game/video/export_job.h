#ifndef MANOTETE_GAME_VIDEO_EXPORT_JOB_H
#define MANOTETE_GAME_VIDEO_EXPORT_JOB_H

#include <chrono>
#include <cstdint>
#include <memory>
#include <string>

namespace manotete::game::core {
class game;
}

namespace manotete::game::video::export_detail {
struct export_job_state;
}

namespace manotete::game::video {
/// Why an export stopped; the editor maps this to localized text.
enum class export_error : std::uint8_t {
    None,
    Empty,
    EncoderUnavailable,
    AudioFailed,
    EncodeFailed,
};

enum class export_phase : std::uint8_t {
    Idle,
    Preparing,
    Rendering,
    Finishing,
    Done,
    Failed,
    Cancelled,
};

/// One background export of the script editor's script: the same preview
/// renders offscreen at a fixed rate while audio and encoding run on worker
/// threads, so the editor stays responsive and the user can cancel anytime.
class export_job {
  public:
    struct settings {
        // Either a filesystem path or an Android content URI.
        std::string path;

        int width = 1280;
        int height = 720;
        int frame_rate = 30;
    };

    /// Whether this platform can encode an MP4.
    static bool supported();

    export_job();
    ~export_job();

    export_job(const export_job &) = delete;
    export_job &operator=(const export_job &) = delete;
    export_job(export_job &&) = delete;
    export_job &operator=(export_job &&) = delete;

    /// Snapshot the script data and start the audio worker and the offscreen
    /// preview; call once when the user confirms the settings.
    /// @param game Game instance whose preview and data are used.
    /// @param chosen Output path, dimensions and frame rate.
    /// @throws std::bad_alloc or std::runtime_error when starting the job
    ///         allocates or the platform encoder is unavailable.
    void start(core::game &game, const settings &chosen);

    /// Advances preparation, renders a bounded number of offscreen frames and
    /// polls the encoder; call every frame while the job is alive.
    /// @param game Game instance whose preview is swapped in for rendering.
    /// @return The phase after this update.
    /// @throws std::bad_alloc or std::runtime_error when teardown or capture
    ///         fails.
    export_phase update(core::game &game);

    /// Requests cancellation; updates stop the capture at once and join the
    /// workers once their current block lets go, so a decode never stalls the
    /// UI.
    void cancel();

    [[nodiscard]] export_phase phase() const;

    /// 0 to 1 while rendering and finishing.
    [[nodiscard]] float progress() const;

    /// Fraction of the soundtrack preparation completed, 0 to 1; the progress
    /// dialog reads it while the job prepares and it stays 1 afterwards.
    [[nodiscard]] float audio_progress() const;

    [[nodiscard]] const settings &chosen() const;
    [[nodiscard]] export_error error() const;

    /// The output path the failure belongs to; empty until `start`.
    [[nodiscard]] const std::string &error_path() const;

    /// Worker detail recorded with the failure, empty when the reason has no
    /// platform text to add.
    [[nodiscard]] const std::string &error_detail() const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;

    /// A unique hidden staging path for the interleaved PCM, so two running
    /// exports never overwrite each other's soundtrack.
    /// @return The staging path.
    /// @throws std::bad_alloc or std::runtime_error when building the path
    ///         fails.
    static std::string make_pcm_path();

    struct teardown_steps {
        bool end_preview = false;
        bool wait_audio = false;
        bool cancel_encoder = false;
        bool reset_encoder = false;
    };

    static void snapshot_plan(export_detail::export_job_state &state,
                              core::game &game);

    static bool render_frame(export_detail::export_job_state &state,
                             core::game &game);

    static void release_capture(export_detail::export_job_state &state);

    static void end_preview(export_detail::export_job_state &state,
                            core::game &game);

    static void remove_pcm(export_detail::export_job_state &state);

    static bool teardown(export_detail::export_job_state &state,
                         core::game *game, const teardown_steps &steps);

    static void release_job(export_detail::export_job_state &state,
                            core::game &game);

    static void fail_job(export_detail::export_job_state &state,
                         core::game &game, export_error cause,
                         std::string detail = {});

    static bool cancel_job(export_detail::export_job_state &state,
                           core::game &game);

    static void abandon_job(export_detail::export_job_state &state);

    static export_phase advance(export_detail::export_job_state &state,
                                core::game &game);

    static void start_finishing(export_detail::export_job_state &state);

    [[nodiscard]] static export_error
    encoder_failure(const export_detail::export_job_state &state);

    static bool start_rendering(export_detail::export_job_state &state,
                                core::game &game);

    static export_phase
    advance_preparing(export_detail::export_job_state &state, core::game &game);

    static bool capture_push_frame(export_detail::export_job_state &state,
                                   core::game &game);

    static export_phase
    advance_rendering(export_detail::export_job_state &state, core::game &game,
                      const std::chrono::steady_clock::time_point &started);

    static export_phase
    advance_finishing(export_detail::export_job_state &state, core::game &game);
};
} // namespace manotete::game::video

#endif // MANOTETE_GAME_VIDEO_EXPORT_JOB_H
