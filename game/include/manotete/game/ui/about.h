#ifndef MANO_GAME_UI_ABOUT_H
#define MANO_GAME_UI_ABOUT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/game/ui/about_types.h"
#include "manotete/game/ui/fade.h"

/// The pane dissolves with the recording manager's details-pane cadence.
#define MANO_ABOUT_DOCUMENT_FADE_IN_SECONDS 0.25F

#define MANO_ABOUT_DOCUMENT_FADE_OUT_SECONDS 0.3F

/// Initializes `state` for the About page; release with
/// `mano_about_state_destroy`.
void mano_about_state_init(mano_about_state_t *state);

/// Releases the owned document text of `state`.
void mano_about_state_destroy(mano_about_state_t *state);

/// Replaces the painted document text of `state` with a copy of `text`.
void mano_about_state_set_document_text(mano_about_state_t *state,
                                        const char *text, size_t size);

#endif // MANO_GAME_UI_ABOUT_H
