#ifndef MANOTETE_GAME_RECORDING_PLAYBACK_OUTPUT_H
#define MANOTETE_GAME_RECORDING_PLAYBACK_OUTPUT_H

#include <cstdint>

namespace manotete::engine::media {
class audio;
struct clip;
} // namespace manotete::engine::media

namespace manotete::game::play {
struct room;
}

namespace manotete::game::recording {
struct voice_event;
}

namespace manotete::game::recording::playback_detail {
class playback_output {
  public:
    /// Queues one timeline voice at its recorded position, trimmed to the
    /// offset the playhead already passed. A null audio device leaves decoding
    /// and scheduling working without output.
    static void append_timeline_voice(engine::media::audio *audio,
                                      const play::room &room,
                                      const voice_event &voice,
                                      const engine::media::clip &clip,
                                      std::uint64_t offset_ms,
                                      const void *owner);

    /// Plays one history clip centered and dry; false when the clip cannot
    /// sound, so the caller clears the utterance instead of waiting for it.
    static bool append_history_voice(engine::media::audio *audio,
                                     const engine::media::clip &clip,
                                     const void *owner);

    /// Stops every voice queued under one owner and leaves the others sounding.
    static void stop_owner_voices(engine::media::audio *audio,
                                  const void *owner);
};
} // namespace manotete::game::recording::playback_detail

#endif // MANOTETE_GAME_RECORDING_PLAYBACK_OUTPUT_H
