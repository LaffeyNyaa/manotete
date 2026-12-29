#ifndef MANO_ENGINE_UI_SPLASH_SCREEN_TYPES_H
#define MANO_ENGINE_UI_SPLASH_SCREEN_TYPES_H

/// Which startup stage the one loading screen reports, so its title names the
/// work still running while the bar spans every stage.
typedef enum mano_splash_phase {
    MANO_SPLASH_PHASE_MIGRATE = 0,
    MANO_SPLASH_PHASE_SHADERS,
    MANO_SPLASH_PHASE_FONTS
} mano_splash_phase_t;

#endif // MANO_ENGINE_UI_SPLASH_SCREEN_TYPES_H
