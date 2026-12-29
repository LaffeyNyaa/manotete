#include "manotete/game/play/voice_rules.h"

#include <math.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/media/audio.h"
#include "manotete/game/data/model_types.h"
#include "manotete/game/play/voice_rules_types.h"

// -1 is the wire contract value for "no scene".
#define SCENE_SHIFT 32U
#define INDOOR_ECHO_BIT (1ULL << SCENE_SHIFT)

static float clamp_float(float value, float low, float high) {
    if (value < low) {
        return low;
    }

    if (value > high) {
        return high;
    }

    return value;
}

uint64_t mano_play_pack_voice_context(const mano_play_voice_context_t *source) {
    if (source == NULL) {
        return 0ULL;
    }

    const uint64_t scene =
        (uint64_t)(uint32_t)(source->has_scene
                                 ? source->scene
                                 : MANO_PLAY_VOICE_CONTEXT_NO_SCENE);

    const uint64_t indoor = source->indoor_echo ? INDOOR_ECHO_BIT : 0ULL;
    return scene | indoor;
}

mano_play_voice_context_t mano_play_unpack_voice_context(uint64_t packed) {
    const uint32_t scene = (uint32_t)packed;
    const int32_t stored_scene = (int32_t)scene;

    // -1 is the wire contract value for "no scene".
    const bool has_scene = stored_scene >= 0;

    return (mano_play_voice_context_t){
        .has_scene = has_scene,
        .scene = has_scene ? stored_scene : 0,
        .indoor_echo = (packed & INDOOR_ECHO_BIT) != 0ULL,
    };
}

bool mano_play_voice_floor_blocked(const float source_position[3],
                                   const float listener_position[3]) {
    if (source_position == NULL || listener_position == NULL) {
        return false;
    }

    return lroundf(source_position[1] / MANO_FLOOR_HEIGHT) !=
           lroundf(listener_position[1] / MANO_FLOOR_HEIGHT);
}

mano_voice_gains_t
mano_play_compute_voice_gains(const float source_position[3],
                              const mano_voice_listener_t *listener,
                              float volume) {
    if (source_position == NULL || listener == NULL ||
        mano_play_voice_floor_blocked(source_position, listener->position)) {
        return (mano_voice_gains_t){0.0F, 0.0F};
    }

    const float dx = source_position[0] - listener->position[0];
    const float dy = source_position[1] - listener->position[1];
    const float dz = source_position[2] - listener->position[2];

    const float sine = sinf(listener->yaw);
    const float cosine = cosf(listener->yaw);
    const float right = (dx * cosine) - (dz * sine);

    const float distance = sqrtf((dx * dx) + (dy * dy) + (dz * dz));

    const float attenuation = clamp_float(
        1.0F - (distance / MANO_PLAY_VOICE_MAX_DISTANCE), 0.0F, 1.0F);

    const float pan = clamp_float(right / (fabsf(right) + 1.5F), -1.0F, 1.0F);

    return (mano_voice_gains_t){
        .left = sqrtf((1.0F - pan) * 0.5F) * attenuation * volume,
        .right = sqrtf((1.0F + pan) * 0.5F) * attenuation * volume,
    };
}

mano_reverb_send_t
mano_play_select_reverb(const mano_play_voice_context_t *source,
                        const mano_play_voice_context_t *listener) {
    if (source == NULL || listener == NULL || !source->has_scene ||
        !listener->has_scene) {
        return MANO_REVERB_SEND_DRY;
    }

    if (source->scene != listener->scene) {
        return source->indoor_echo ? MANO_REVERB_SEND_WALL_INDOOR
                                   : MANO_REVERB_SEND_WALL;
    }

    return source->indoor_echo ? MANO_REVERB_SEND_INDOOR : MANO_REVERB_SEND_DRY;
}

mano_voice_acoustics_t
mano_play_voice_acoustics_for(const mano_voice_pose_t *source,
                              const mano_voice_listener_t *listener) {
    if (source == NULL || listener == NULL) {
        return (mano_voice_acoustics_t){
            .gains = {0.0F, 0.0F},
            .send = MANO_REVERB_SEND_DRY,
        };
    }

    const mano_play_voice_context_t from =
        mano_play_unpack_voice_context(source->context);

    const mano_play_voice_context_t to =
        mano_play_unpack_voice_context(listener->context);

    return (mano_voice_acoustics_t){
        .gains =
            mano_play_compute_voice_gains(source->position, listener, 1.0F),
        .send = mano_play_select_reverb(&from, &to),
    };
}

static mano_voice_acoustics_t
voice_acoustics_thunk(const mano_voice_pose_t *source,
                      const mano_voice_listener_t *listener, void *user) {
    (void)user;
    return mano_play_voice_acoustics_for(source, listener);
}

mano_voice_rule_t mano_play_make_voice_rule(void) {
    return (mano_voice_rule_t){
        .function = &voice_acoustics_thunk,
        .user = NULL,
    };
}
