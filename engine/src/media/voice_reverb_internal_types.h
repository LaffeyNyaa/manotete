#ifndef MANOTETE_ENGINE_MEDIA_VOICE_REVERB_INTERNAL_TYPES_H
#define MANOTETE_ENGINE_MEDIA_VOICE_REVERB_INTERNAL_TYPES_H

namespace manotete::engine::media {
/// The two gains one comb pass mixes its delayed tap with; bundled because two
/// adjacent floats invite passing feedback as damping.
struct comb_tuning {
    float feedback = 0.0F;
    float damping = 0.0F;
};
} // namespace manotete::engine::media

#endif // MANOTETE_ENGINE_MEDIA_VOICE_REVERB_INTERNAL_TYPES_H
