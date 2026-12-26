#ifndef MANOTETE_ENGINE_MEDIA_VOICE_REVERB_H
#define MANOTETE_ENGINE_MEDIA_VOICE_REVERB_H

#include <cstdint>
#include <memory>

#include "manotete/engine/media/voice_reverb_types.h"

namespace manotete::engine::media {
/// The voice reverberation shared by the live mix and the offline export: a
/// dark tail for voices heard through a wall, and an indoor unit that adds
/// separated, decaying reflections so its echo stays audible. Both units
/// process mono 48 kHz samples so the exported video sounds like the preview.
class voice_reverb {
  public:
    voice_reverb();
    ~voice_reverb();

    voice_reverb(const voice_reverb &) = delete;
    voice_reverb &operator=(const voice_reverb &) = delete;
    voice_reverb(voice_reverb &&) = delete;
    voice_reverb &operator=(voice_reverb &&) = delete;

    void reset();

    /// `filter` belongs to that voice.
    /// @param mode Reverb unit to feed; `Wall` and `WallIndoor` return the
    /// muffled dry sample.
    /// @param filter Per-utterance wall filter state.
    /// @param wet_gain Scales only the reverb send.
    /// @return Dry sample to mix.
    float send(float sample, reverb_send mode, wall_filter &filter,
               float wet_gain = 1.0F);

    /// Advances both units by one frame and adds their wet returns to
    /// `stereo`; call once per output frame, after every `send`.
    void frame(const stereo_frame &stereo);

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::media

#endif // MANOTETE_ENGINE_MEDIA_VOICE_REVERB_H
