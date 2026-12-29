#ifndef MANO_GAME_UI_NEW_GAME_ONLINE_TYPES_H
#define MANO_GAME_UI_NEW_GAME_ONLINE_TYPES_H

#include <stdbool.h>

/// The enabled and checked states of the speech, translation and computer
/// player rows.
typedef struct mano_voice_row_state {
    bool tts_checked;
    bool tts_online_checked;
    bool tts_online_enabled;
    bool tts_config_enabled;
    bool mt_checked;
    bool mt_enabled;
    bool mt_online_checked;
    bool mt_online_enabled;
    bool mt_config_enabled;
    bool bots_checked;
    bool bots_online_checked;
    bool bots_online_enabled;
    bool bots_config_enabled;
} mano_voice_row_state_t;

#endif // MANO_GAME_UI_NEW_GAME_ONLINE_TYPES_H
