#ifndef MANO_GAME_UI_MENU_BACKGROUND_SUBTITLE_H
#define MANO_GAME_UI_MENU_BACKGROUND_SUBTITLE_H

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

/// Releases the owned line of `subtitle` and resets it.
void mano_menu_subtitle_destroy(mano_menu_subtitle_t *subtitle);

/// Hides the line and moves `floor_ms` to `playhead_ms`, so the next watched
/// recording does not show what it played before.
void mano_menu_subtitle_reset(mano_menu_subtitle_t *subtitle,
                              uint64_t playhead_ms);

/// Latches a newly heard utterance and advances its fade.
/// @param room Room state of the watched recording.
/// @param dialog_ms Timestamp of the active dialog line in milliseconds.
/// @param voice_active Whether a voice is sounding right now.
/// @param position Playback position in seconds.
/// @param delta Seconds since the previous frame.
void mano_menu_subtitle_advance(mano_menu_subtitle_t *subtitle,
                                const char *speaker_name, size_t speaker_size,
                                const char *text, size_t text_size,
                                bool dialog_active, bool dialog_voice,
                                uint64_t dialog_ms, bool voice_active,
                                double position, double delta);

/// @return The scene the on-screen line came from, or false when none.
bool mano_menu_subtitle_scene(const mano_menu_subtitle_t *subtitle,
                              int *out_scene);

/// Draws the line over the stage with its 1dp black offset copy.
void mano_menu_subtitle_draw(mano_frame_t *frame,
                             const mano_menu_subtitle_t *subtitle);

#endif // MANO_GAME_UI_MENU_BACKGROUND_SUBTITLE_H
