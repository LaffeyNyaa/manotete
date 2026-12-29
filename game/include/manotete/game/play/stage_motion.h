#ifndef MANO_GAME_PLAY_STAGE_MOTION_H
#define MANO_GAME_PLAY_STAGE_MOTION_H

/// Height scale of a humanoid standing sprite, shared by the played stage and
/// the editor's stage so a character stands at the same size in both.
#define MANO_PLAY_STAGE_SPRITE_SCALE 1.8F

/// Fraction of the frame height left above a standing sprite.
#define MANO_PLAY_STAGE_SPRITE_TOP_GAP 0.08F

/// Largest share of the frame height a non-humanoid expression may use.
#define MANO_PLAY_STAGE_NON_HUMANOID_HEIGHT 0.55F

/// Largest share of the frame width a non-humanoid expression may use.
#define MANO_PLAY_STAGE_NON_HUMANOID_WIDTH 0.85F

/// Opacity below which a sprite is no longer drawn.
#define MANO_PLAY_STAGE_MINIMUM_OPACITY 0.002F

/// Seconds one direction of a scene cross-fade takes.
#define MANO_PLAY_STAGE_SCENE_FADE_SECONDS 0.35F

/// Seconds a sprite takes to fade fully in or out.
#define MANO_PLAY_STAGE_SPRITE_FADE_SECONDS 0.35F

/// Per-second rate of a sprite fade.
#define MANO_PLAY_STAGE_SPRITE_FADE_RATE                                       \
    (1.0F / MANO_PLAY_STAGE_SPRITE_FADE_SECONDS)

/// Undamped angular frequency of the critically damped sprite slide.
#define MANO_PLAY_STAGE_SPRITE_SLIDE_OMEGA 10.0F

/// Per-second rate of an expression cross-fade.
#define MANO_PLAY_STAGE_SPRITE_EXPRESSION_FADE_RATE 5.0F

#endif // MANO_GAME_PLAY_STAGE_MOTION_H
