#pragma once

namespace mano::game::play::stage_motion {

/** Shared by the played stage and the editor's stage, so a character stands and
    slides exactly where it will play. */
inline constexpr float sprite_scale = 1.8f;

inline constexpr float sprite_top_gap = 0.08f;

/** Widest width/height ratio still shown as a humanoid standing sprite; a
    wider image is a whole picture rather than an upper body, so it is fitted
    instead of filling the screen. A drawn bust sits near 0.4 (a 777x1920
    sprite is 0.405), while a near-square whole picture such as a 1486x1920
    portrait is 0.774, so the cut sits between them. */
inline constexpr float sprite_non_humanoid_aspect = 0.6f;

/** Largest share of the screen height a non-humanoid sprite may use, so a wide
    picture stays clear of the dialog box and the hud below it. */
inline constexpr float sprite_non_humanoid_height = 0.55f;

/** Largest share of the screen width a non-humanoid sprite may use, so a very
    wide picture keeps its ratio without touching either edge. */
inline constexpr float sprite_non_humanoid_width = 0.85f;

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
