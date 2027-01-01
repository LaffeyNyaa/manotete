#include "manotete/game/ui/script_voice_panel.h"

#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/assets/online_voice.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/settings.h"
#include "manotete/game/data/tone.h"

bool mano_script_voice_panel_tone_supported(const mano_game_t *game) {
    const mano_settings_t *settings = mano_game_settings_const(game);

    return mano_asset_tts_supports_tone((mano_asset_voice_model_ref_t){
               settings->online_tts_provider,
               settings->online_tts_provider != NULL
                   ? strlen(settings->online_tts_provider)
                   : 0,
               settings->online_tts_model,
               settings->online_tts_model != NULL
                   ? strlen(settings->online_tts_model)
                   : 0,
           }) == MANO_OK;
}

int mano_script_voice_panel_tone_count(void) {
    return (int)MANO_TTS_TONE_COUNT;
}
