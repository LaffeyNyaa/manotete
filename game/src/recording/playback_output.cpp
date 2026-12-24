#include "manotete/game/recording/playback_output.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "manotete/engine/media/audio.h"
#include "manotete/game/net/script_host.h"
#include "manotete/game/play/room.h"
#include "manotete/game/play/voice_rules.h"
#include "manotete/game/recording/event.h"
#include "manotete/game/recording/replay_state.h"

namespace manotete::game::recording::playback_detail {
namespace {
/// A jump shorter than this is inaudible, so the whole clip is appended and
/// needs no copy.
constexpr std::uint64_t voice_trim_threshold_ms = 50;
} // namespace

void playback_output::append_timeline_voice(engine::media::audio *audio,
                                            const play::room &room,
                                            const voice_event &voice,
                                            const engine::media::clip &clip,
                                            std::uint64_t offset_ms,
                                            const void *owner) {
    if (audio == nullptr) {
        return;
    }

    engine::media::clip trimmed;
    const engine::media::clip *chunk = &clip;

    if (offset_ms >= voice_trim_threshold_ms) {
        trimmed = trim_voice(clip, offset_ms);

        if (trimmed.samples.empty()) {
            return;
        }

        chunk = &trimmed;
    }

    // A script voice belongs to no player position, so the live room plays it
    // where the listener stands; the replay mirrors that from the recorded
    // player's own scene instead of the scene the host spoke in.
    std::optional<std::int32_t> scene = voice.scene;
    bool script_voice = false;

    if (voice.utterance >= net::script_utterance_base) {
        scene = room.current_scene().value_or(0);
        script_voice = true;
    }

    const std::array<float, 3> silence{};
    std::array<float, 3> position = silence;
    play::voice_context context = {.scene = scene, .indoor_echo = false};

    if (scene.has_value() &&
        static_cast<std::size_t>(*scene) < room.map.scenes.size()) {
        const play::scene &source_scene =
            room.map.scenes.at(static_cast<std::size_t>(*scene));

        // A script line echoes with the map scene its script entry binds,
        // which only the staged line carries; the listener's own scene says
        // nothing about the story's room, exactly as live.
        const bool script_echo =
            room.script.active &&
            voice.utterance == room.script.line.utterance &&
            room.script.line.echo;

        position = source_scene.position;

        context = {
            .scene = scene,
            .indoor_echo =
                script_voice ? script_echo : source_scene.indoor_echo,
        };
    }

    const engine::media::voice_pose source = {
        .position = position,
        .context = play::pack_voice_context(context),
    };

    audio->append_voice(voice.speaker, voice.utterance, *chunk, source, true,
                        owner);
}

bool playback_output::append_history_voice(engine::media::audio *audio,
                                           const engine::media::clip &clip,
                                           const void *owner) {
    if (audio == nullptr || clip.samples.empty() || clip.sample_rate <= 0) {
        return false;
    }

    audio->append_dry_voice(clip, owner);

    return true;
}

void playback_output::stop_owner_voices(engine::media::audio *audio,
                                        const void *owner) {
    if (audio != nullptr) {
        audio->stop_voices(owner);
    }
}
} // namespace manotete::game::recording::playback_detail
