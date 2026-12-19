#include "manotete/game/play/voice_rules.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>

#include "manotete/engine/media/audio.h"
#include "manotete/game/data/model.h"

namespace manotete::game::play {
using engine::media::reverb_send;
using engine::media::voice_acoustics;
using engine::media::voice_gains;
using engine::media::voice_listener;
using engine::media::voice_pose;
using engine::media::voice_rule;

namespace {
constexpr std::uint64_t scene_shift = 32U;

constexpr std::uint64_t indoor_echo_bit = 1ULL << scene_shift;
} // namespace

std::uint64_t pack_voice_context(const voice_context &source) {
    // -1 is the wire contract value for "no scene".
    const std::uint64_t scene = static_cast<std::uint32_t>(
        source.scene.value_or(voice_context_no_scene));

    const std::uint64_t indoor = source.indoor_echo ? indoor_echo_bit : 0ULL;
    return scene | indoor;
}

voice_context unpack_voice_context(std::uint64_t packed) {
    const auto scene = static_cast<std::uint32_t>(packed);

    // -1 is the wire contract value for "no scene".
    const auto stored_scene = static_cast<std::int32_t>(scene);

    return voice_context{
        .scene = stored_scene >= 0 ? std::optional<std::int32_t>{stored_scene}
                                   : std::nullopt,
        .indoor_echo = (packed & indoor_echo_bit) != 0ULL,
    };
}

bool voice_floor_blocked(const std::array<float, 3> &source_position,
                         const std::array<float, 3> &listener_position) {
    return std::lroundf(source_position.at(1) / data::floor_height) !=
           std::lroundf(listener_position.at(1) / data::floor_height);
}

voice_gains compute_voice_gains(const std::array<float, 3> &source_position,
                                const voice_listener &listener, float volume) {
    if (voice_floor_blocked(source_position, listener.position)) {
        return voice_gains{};
    }

    const float dx = source_position.at(0) - listener.position.at(0);
    const float dy = source_position.at(1) - listener.position.at(1);
    const float dz = source_position.at(2) - listener.position.at(2);

    const float sine = std::sin(listener.yaw);
    const float cosine = std::cos(listener.yaw);
    const float right = (dx * cosine) - (dz * sine);

    const float distance = std::sqrt((dx * dx) + (dy * dy) + (dz * dz));

    const float attenuation =
        std::clamp(1.0F - (distance / voice_max_distance), 0.0F, 1.0F);

    const float pan =
        std::clamp(right / (std::fabs(right) + 1.5F), -1.0F, 1.0F);

    return voice_gains{
        .left = std::sqrt((1.0F - pan) * 0.5F) * attenuation * volume,
        .right = std::sqrt((1.0F + pan) * 0.5F) * attenuation * volume,
    };
}

reverb_send select_reverb(const voice_context &source,
                          const voice_context &listener) {
    if (!source.scene.has_value() || !listener.scene.has_value()) {
        return reverb_send::Dry;
    }

    if (*source.scene != *listener.scene) {
        return source.indoor_echo ? reverb_send::WallIndoor : reverb_send::Wall;
    }

    return listener.indoor_echo ? reverb_send::Indoor : reverb_send::Dry;
}

voice_acoustics voice_acoustics_for(const voice_pose &source,
                                    const voice_listener &listener) {
    const voice_context from = unpack_voice_context(source.context);
    const voice_context to = unpack_voice_context(listener.context);

    return voice_acoustics{
        .gains = compute_voice_gains(source.position, listener, 1.0F),
        .send = select_reverb(from, to),
    };
}

voice_rule make_voice_rule() { return &voice_acoustics_for; }
} // namespace manotete::game::play
