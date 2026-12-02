#pragma once

namespace mano::game::play::stage_motion {

/** Shared by the played stage and the editor's stage, so a character stands and
    slides exactly where it will play. */
inline constexpr float sprite_scale = 1.8f;

inline constexpr float sprite_top_gap = 0.08f;

/** Opacity at which a sprite counts as gone and stops being drawn. */
inline constexpr float sprite_minimum_opacity = 0.002f;

/** Seconds one direction of a scene cross-fade takes. */
inline constexpr float scene_fade_seconds = 0.35f;

/** Per-second rates of a sprite's fade, critically damped slide and expression
    cross-fade; the played stage animates with exactly these. */
inline constexpr float sprite_fade_rate = 6.0f;

inline constexpr float sprite_slide_omega = 10.0f;

inline constexpr float sprite_expression_fade_rate = 5.0f;

} // namespace mano::game::play::stage_motion
