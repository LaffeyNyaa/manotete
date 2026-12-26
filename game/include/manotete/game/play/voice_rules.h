#ifndef MANOTETE_GAME_PLAY_VOICE_RULES_H
#define MANOTETE_GAME_PLAY_VOICE_RULES_H

#include <array>
#include <cstdint>
#include <optional>

#include "manotete/engine/media/audio.h"

namespace manotete::game::play {
/// Metres a voice carries before it falls silent. The room model owns this
/// because the distance is how its scenes are spaced; the mixer only runs the
/// rule it is handed, so the number lives here and not in the engine.
inline constexpr float voice_max_distance = 5.0F;

/// The room facts the audible rule needs about one voice or one listener. The
/// mixer carries them as an opaque token, so they stay game vocabulary.
/// `scene` is empty while the place is unknown.
struct voice_context {
    std::optional<std::int32_t> scene;
    bool indoor_echo = false;
};

/// The packed token keeps this int32 for a context without a scene, exactly
/// as the wire and the audio mixer have always carried it; in memory the
/// field above stays an empty optional.
inline constexpr std::int32_t voice_context_no_scene = -1;

/// Packs a context into that opaque token. The scene keeps the low half's
/// int32 bit pattern, which lets the unknown-scene sentinel survive the round
/// trip rather than turn into a huge index, and the echo flag rides one bit
/// above it, leaving the rest free for a further fact.
std::uint64_t pack_voice_context(const voice_context &source);

/// Reads back what `pack_voice_context` wrote.
voice_context unpack_voice_context(std::uint64_t packed);

/// Whether a ceiling separates the two positions, which makes a voice between
/// them imperceptible. The storeys come from the map's own floor height.
bool voice_floor_blocked(const std::array<float, 3> &source_position,
                         const std::array<float, 3> &listener_position);

/// Stereo gains for one source at unit volume: both zero when a floor separates
/// it from the listener, otherwise a linear falloff over `voice_max_distance`,
/// panned toward the source and split for equal power.
engine::media::voice_gains
compute_voice_gains(const std::array<float, 3> &source_position,
                    const engine::media::voice_listener &listener,
                    float volume);

/// Which reverberation unit carries an utterance between two contexts. A known
/// pair of different scenes muffles it through a wall and keeps the speaking
/// scene's echo when that scene echoes; a voice whose source and listener share
/// a scene takes the indoor unit when the source echoes, so a script's stored
/// echo outranks its listener's live scene. An unknown scene stays dry. Gains
/// are decided apart from this, so a voice a floor silences still reports the
/// send its scenes imply.
engine::media::reverb_send select_reverb(const voice_context &source,
                                         const voice_context &listener);

/// The room's whole audible rule: gains and send for one source and listener,
/// in the pair the mixer asks for each mix frame.
engine::media::voice_acoustics
voice_acoustics_for(const engine::media::voice_pose &source,
                    const engine::media::voice_listener &listener);

/// The rule to install on `engine::media::audio::set_rule`, so playback and
/// replay hear exactly the room the helpers above describe; a caller that mixes
/// without a device, such as the video export, asks those helpers directly.
engine::media::voice_rule make_voice_rule();
} // namespace manotete::game::play

#endif // MANOTETE_GAME_PLAY_VOICE_RULES_H
