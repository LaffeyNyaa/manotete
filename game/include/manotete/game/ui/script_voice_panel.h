#ifndef MANO_GAME_UI_SCRIPT_VOICE_PANEL_H
#define MANO_GAME_UI_SCRIPT_VOICE_PANEL_H

#include <stdbool.h>

typedef struct mano_game mano_game_t;

/// @return True when the configured online speech model accepts a tone prompt.
bool mano_script_voice_panel_tone_supported(const mano_game_t *game);

/// @return Number of tone choices the editor offers.
int mano_script_voice_panel_tone_count(void);

#endif // MANO_GAME_UI_SCRIPT_VOICE_PANEL_H
