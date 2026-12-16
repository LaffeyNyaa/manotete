#ifndef MANOTETE_ENGINE_MEDIA_VOICE_REVERB_H
#define MANOTETE_ENGINE_MEDIA_VOICE_REVERB_H

#include <cstdint>
#include <memory>

namespace manotete::engine::media {
/** One-pole low-pass state of a voice heard through a wall. Every utterance
    keeps its own so one voice's filter tail never leaks into another's. */
struct wall_filter {
    float state = 0.0F;
};

enum class reverb_send : std::uint8_t {
    Dry,
    Wall,

    /** Muffles the sample like `Wall` while the muffled signal also feeds the
        indoor unit, so a voice heard through a wall from an echoing room keeps
        that room's reverb instead of losing it with the muffle. */
    WallIndoor,

    Indoor,
};

/** The two channels of one voice frame the reverb adds its wet output to;
    bundled because two adjacent same-typed outputs invite swapping, held by
    pointer because a POD may not carry reference members. */
struct stereo_frame {
    float *left;
    float *right;
};

/** The voice reverberation shared by the live mix and the offline export: a
    dark tail for voices heard through a wall, and an indoor unit that adds
    separated, decaying reflections so its echo stays audible. Both units
    process mono 48 kHz samples so the exported video sounds like the preview.
 */
class voice_reverb {
  public:
    voice_reverb();
    ~voice_reverb();

    voice_reverb(const voice_reverb &) = delete;
    voice_reverb &operator=(const voice_reverb &) = delete;
    voice_reverb(voice_reverb &&) = delete;
    voice_reverb &operator=(voice_reverb &&) = delete;

    void reset();

    /** Feeds one sample of one voice into the selected unit and returns the
        dry sample to mix; `Wall` and `WallIndoor` return the muted, muffled
        sample instead. `filter` belongs to that voice. `wet_gain` scales only
        the reverb send, leaving the returned dry sample unchanged. */
    float send(float sample, reverb_send mode, wall_filter &filter,
               float wet_gain = 1.0F);

    /** Advances both units by one frame and adds their wet returns to
        `stereo`; call once per output frame, after every `send`. */
    void frame(const stereo_frame &stereo);

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::media

#endif // MANOTETE_ENGINE_MEDIA_VOICE_REVERB_H
