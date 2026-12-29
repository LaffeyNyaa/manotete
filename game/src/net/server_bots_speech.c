#include <stdlib.h>
#include <string.h>

#include "manotete/game/data/model_types.h"
#include "manotete/game/net/bot_brain.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/server_bots.h"
#include "manotete/game/net/server_bots_status.h"

bool mano_bot_scenes_audible(const mano_map_t *map, int32_t from, int32_t to) {
    if (map == NULL || from == to) {
        return false;
    }

    size_t count = 0U;
    int32_t *path = mano_bot_path_to_scene(map, from, to, &count);
    const bool audible = path != NULL;
    free(path);
    return audible;
}

bool mano_bot_utterance_perceived(const mano_server_bot_t *bot,
                                  uint32_t utterance, int32_t scene, float x,
                                  float y, float z) {
    (void)x;
    (void)y;
    (void)z;

    if (bot == NULL || utterance == 0U) {
        return false;
    }

    for (size_t index = 0U; index < bot->voice_wait_count; ++index) {
        const mano_bot_voice_wait_t *wait =
            &bot->voice_waits[(bot->voice_wait_head + index) %
                              MANO_BOT_VOICE_WAIT_LIMIT];

        if (wait->utterance == utterance &&
            (!wait->has_scene || wait->scene == scene)) {
            return false;
        }
    }

    return true;
}
