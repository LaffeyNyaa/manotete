#ifndef MANOTETE_GAME_VIDEO_SOUNDTRACK_MIXER_H
#define MANOTETE_GAME_VIDEO_SOUNDTRACK_MIXER_H

#include <cstddef>
#include <string>

#include "manotete/engine/media/audio.h"
#include "manotete/engine/media/clip.h"
#include "manotete/engine/media/stereo_clip.h"
#include "manotete/engine/media/voice_reverb.h"
#include "manotete/engine/media/voice_reverb_types.h"
#include "manotete/game/video/timeline.h"

namespace manotete::game::video::detail {
/// One streaming block's worth of decode cursors: which line has begun and how
/// far its voice and music have advanced.
class soundtrack_mixer {
  public:
    /// Decodes the voice and switches the looping music track for every
    /// timeline line the playhead at `frame` has reached.
    /// @param plan Precomputed measurements reused by layout.
    /// @param timeline Read-only export_timeline borrowed for the call.
    /// @param frames_per_video_frame Output frames one timeline frame covers.
    /// @param frame Position in the soundtrack being mixed, in output samples.
    /// @throws std::runtime_error when a voice or music track cannot be
    /// decoded.
    void start_due_lines(const export_plan &plan,
                         const export_timeline &timeline,
                         std::size_t frames_per_video_frame, std::size_t frame);

    /// Adds the current voice's interpolated sample to the frame's levels.
    /// @param gains Read-only engine::media::voice_gains borrowed for the call.
    /// @param reverb Borrowed engine::media::voice_reverb supplied by the
    /// caller.
    /// @param levels Borrowed engine::media::stereo_frame supplied by the
    /// caller.
    void mix_voice(const engine::media::voice_gains &gains,
                   engine::media::voice_reverb &reverb,
                   engine::media::stereo_frame &levels);

    /// Adds the looping music track's frame to the levels.
    /// @param levels Borrowed engine::media::stereo_frame supplied by the
    /// caller.
    void mix_music(engine::media::stereo_frame &levels);

    /// @return Samples mixed so far, one per output frame.
    [[nodiscard]] std::size_t sample() const;

    /// Counts the block just mixed.
    /// @param frames Output frames written by the block.
    void advance(std::size_t frames);

  private:
    /// Decodes the line's voice and switches the looping music track when the
    /// line asks for another one.
    /// @param plan Precomputed measurements reused by layout.
    /// @param index Zero-based index into the line list.
    /// @throws std::runtime_error when the operation rejects its input or
    /// fails.
    void start_line(const export_plan &plan, std::size_t index);

    std::size_t next_line_ = 0;
    std::size_t sample_ = 0;

    engine::media::clip voice_clip_;
    engine::media::wall_filter voice_filter_;
    engine::media::reverb_send voice_mode_ = engine::media::reverb_send::Dry;
    double voice_position_ = 0.0;
    double voice_step_ = 1.0;
    bool voice_active_ = false;

    engine::media::stereo_clip music_clip_;
    std::string music_path_;
    float music_gain_ = 0.0F;
    std::size_t music_position_ = 0;
    bool music_active_ = false;
};
} // namespace manotete::game::video::detail

#endif // MANOTETE_GAME_VIDEO_SOUNDTRACK_MIXER_H
