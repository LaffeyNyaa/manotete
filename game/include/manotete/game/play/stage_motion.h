#ifndef MANOTETE_GAME_PLAY_STAGE_MOTION_H
#define MANOTETE_GAME_PLAY_STAGE_MOTION_H

namespace manotete::game::play::stage_motion {
/** Shared by the played stage and the editor's stage, so a character stands and
    slides exactly where it will play. */
inline constexpr float sprite_scale = 1.8F;

inline constexpr float sprite_top_gap = 0.08F;

/** Largest share of the screen height a sprite of a character not marked
    humanoid may use, so its whole picture stays clear of the dialog box and
    the hud below it. */
inline constexpr float sprite_non_humanoid_height = 0.55F;

/** Largest share of the screen width a sprite of a character not marked
    humanoid may use, so a very wide picture keeps its ratio without touching
    either edge. */
inline constexpr float sprite_non_humanoid_width = 0.85F;

/** Opacity at which a sprite counts as gone and stops being drawn. */
inline constexpr float sprite_minimum_opacity = 0.002F;

/** Seconds one direction of a scene cross-fade takes. */
inline constexpr float scene_fade_seconds = 0.35F;

/** Seconds a sprite takes to fade fully in or out. A speaker change cross-fades
    the outgoing and incoming sprites over this, so the stage, the replay and
    the menu backdrop all reveal a new standing group the same way. */
inline constexpr float sprite_fade_seconds = 0.35F;

/** Per-second rates of a sprite's fade, critically damped slide and expression
    cross-fade; the played stage animates with exactly these. */
inline constexpr float sprite_fade_rate = 1.0F / sprite_fade_seconds;

inline constexpr float sprite_slide_omega = 10.0F;

inline constexpr float sprite_expression_fade_rate = 5.0F;
} // namespace manotete::game::play::stage_motion

#endif // MANOTETE_GAME_PLAY_STAGE_MOTION_H
