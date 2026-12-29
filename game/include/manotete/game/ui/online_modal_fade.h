#ifndef MANO_GAME_UI_ONLINE_MODAL_FADE_H
#define MANO_GAME_UI_ONLINE_MODAL_FADE_H

#include "manotete/game/ui/online_api_dialog_types.h"

/// Speed, in opacity units per second, of the online modal fades.
#define MANO_ONLINE_MODAL_FADE_SPEED 8.0F

/// Advances the fade of one online configuration modal toward what its open
/// and closing flags ask for.
void mano_online_modal_fade_advance_config(mano_online_config_modal_t *modal,
                                           float delta);

/// Advances the fade of the cloned voice modal and its delete confirmation.
void mano_online_modal_fade_advance_voices(mano_online_voices_modal_t *modal,
                                           float delta);

/// Releases the state a configuration modal held once its fade out ended.
void mano_online_modal_fade_release_config(mano_online_config_modal_t *modal);

/// Marks every queued voice operation unwanted.
void mano_online_modal_fade_cancel_jobs(mano_online_voices_modal_t *modal);

/// Releases the state a cloned voice modal held once its fade out ended.
void mano_online_modal_fade_release_voices(mano_online_voices_modal_t *modal);

#endif // MANO_GAME_UI_ONLINE_MODAL_FADE_H
