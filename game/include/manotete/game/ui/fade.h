#ifndef MANO_GAME_UI_FADE_H
#define MANO_GAME_UI_FADE_H

#include <stdbool.h>

/// Linear opacity approach every screen uses to fade a view in and out.
typedef struct mano_fade {
    float current;
    float target;
    float speed;
} mano_fade_t;

/// @return True when `fade` reached its target.
bool mano_fade_settled(const mano_fade_t *fade);

/// Pins the reveal target from whether the view is wanted, so a call site
/// declares only its open flag instead of rewriting `? 1.0F : 0.0F`.
void mano_fade_sync(mano_fade_t *fade, bool open);

/// @return The clamped alpha the view paints with this frame.
float mano_fade_alpha(const mano_fade_t *fade);

/// @return True while anything is still on screen, open or fading out.
bool mano_fade_visible(const mano_fade_t *fade);

/// @return True while the view is wanted or still on screen, so a dialog may
/// keep its captured title and body until it has fully faded away.
bool mano_fade_alive(const mano_fade_t *fade);

/// @return True when the view is fully revealed and staying, so it may take
/// input; a view already closing has lost its target even while still opaque.
bool mano_fade_revealed(const mano_fade_t *fade);

/// @return True when a closed view has fully faded out, so its snapshot text
/// may be released without shrinking a panel that is still visible.
bool mano_fade_released(const mano_fade_t *fade);

/// Snaps `fade` shut, dropping both its opacity and its target so the next
/// opening fades in from black instead of resuming a stale reveal.
void mano_fade_reset(mano_fade_t *fade);

/// Advances `fade` by `delta` seconds toward its target.
void mano_fade_advance(mano_fade_t *fade, float delta);

#endif // MANO_GAME_UI_FADE_H
