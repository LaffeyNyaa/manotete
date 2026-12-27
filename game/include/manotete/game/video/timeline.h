#ifndef MANOTETE_GAME_VIDEO_TIMELINE_H
#define MANOTETE_GAME_VIDEO_TIMELINE_H

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace manotete::game::video {
/// The rate both the streaming mix and the decoded music share, so a voice's
/// ratio and its block layout are measured against the same clock.
inline constexpr int export_audio_rate = 48000;

/// How one streaming pass over the soundtrack ended: it wrote every block, or
/// the exporter was cancelled between them.
enum class mix_status : std::uint8_t {
    Finished,
    Cancelled,
};

/// Timing constants shared by the script preview and the exporter, so an
/// exported video paces every line exactly like the preview.
inline constexpr double export_scene_fade_in_seconds = 0.35;

inline constexpr double export_scene_fade_out_seconds = 0.35;

inline constexpr double export_scene_fade_seconds =
    export_scene_fade_in_seconds + export_scene_fade_out_seconds;

inline constexpr double export_line_delay_seconds = 5.0;
inline constexpr double export_typing_speed = 32.0;

/// One dialogue line as the exporter snapshots it, with every asset path
/// already resolved so the audio worker never touches the game data.
struct export_line {
    std::string text;
    std::string voice_path;

    /// Empty stops the track that was playing; the path changes only when the
    /// line selects different music.
    std::string music_path;

    float music_gain = 1.0F;

    /// Map scene the line is shown in; empty when it has none.
    std::optional<int> scene;

    /// Script scene entry the line belongs to; a change starts a stage fade.
    std::optional<int> script_scene;

    bool indoor_echo = false;
};

/// Everything the background audio renderer needs.
struct export_plan {
    std::vector<export_line> lines;
    int frame_rate = 30;
    float voice_volume = 1.0F;
    float music_volume = 0.05F;

    /// Where the interleaved 48 kHz stereo 16-bit PCM is written.
    std::string pcm_path;
};

struct timeline_line {
    std::size_t index = 0;

    /// Frame the line's voice starts on, so the soundtrack aligns to the
    /// exported frame sequence instead of drifting by rounding per line.
    int start_frame = 0;

    double start = 0.0;
    double voice = 0.0;
};

struct export_timeline {
    std::vector<timeline_line> lines;

    /// Length of the exported frame sequence; the last frame shows the final
    /// line before the preview closes itself.
    double duration = 0.0;

    int frame_count = 0;

    /// Decoded voice duration per line, zero for silent lines; the offscreen
    /// preview uses it to time each line like the soundtrack.
    std::vector<double> voice_seconds;
};

/// Computes start times and the frame count from the plan and the decoded
/// voice durations. Pure, so the pacing tests run without audio devices.
export_timeline build_export_timeline(const export_plan &plan,
                                      const std::vector<double> &voice_seconds);

/// Result of the background audio render; the exporter copies it out once the
/// worker reports completion.
struct audio_result {
    export_timeline timeline;
    bool ok = false;
    bool cancelled = false;

    /// Set when the soundtrack failed at its temporary PCM file, so the
    /// exporter can report a write failure instead of a generic audio one.
    bool write_failed = false;

    std::string error;

    /// Fraction of the soundtrack produced, 0 to 1; the audio worker stores it
    /// and the progress dialog loads it while the job is still preparing, so
    /// unlike the other fields it is read before the worker finishes. A plain
    /// float would race between those threads, while this single independent
    /// number needs no ordering beyond a relaxed atomic.
    std::atomic<float> progress{0.0F};
};

/// Decodes every voice and music track, applies the scene indoor echo, and
/// writes the whole soundtrack to `plan.pcm_path`. Runs on a worker thread,
/// observes `cancel`, and fills `result.progress` as it goes.
void render_export_audio(const export_plan &plan, audio_result &result,
                         const std::atomic<bool> &cancel);
} // namespace manotete::game::video

#endif // MANOTETE_GAME_VIDEO_TIMELINE_H
