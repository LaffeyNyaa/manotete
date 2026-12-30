#ifndef MANO_GAME_UI_MENU_BACKGROUND_SUBTITLE_TYPES_H
#define MANO_GAME_UI_MENU_BACKGROUND_SUBTITLE_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct mano_frame mano_frame_t;

/// One line of background chatter and its fade, latched from the watched
/// recording.
typedef enum mano_menu_subtitle_phase {
    MANO_MENU_SUBTITLE_PHASE_HIDDEN = 0,
    MANO_MENU_SUBTITLE_PHASE_FADE_IN,
    MANO_MENU_SUBTITLE_PHASE_HOLD,
    MANO_MENU_SUBTITLE_PHASE_FADE_OUT
} mano_menu_subtitle_phase_t;

typedef struct mano_menu_subtitle {
    mano_menu_subtitle_phase_t state;
    float alpha;
    bool shown;
    bool voiced;
    bool voice_seen;
    uint64_t dialog_ms;
    bool has_scene;
    int scene;
    uint64_t floor_ms;
    char *line;
} mano_menu_subtitle_t;

#endif // MANO_GAME_UI_MENU_BACKGROUND_SUBTITLE_TYPES_H
