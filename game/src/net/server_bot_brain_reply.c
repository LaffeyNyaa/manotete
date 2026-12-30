#include "manotete/game/net/server_bot_brain_reply.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/game/net/bot_brain.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/server_bots.h"

char *mano_bot_display_name(const mano_server_bot_t *bot) {
    if (bot == NULL) {
        return NULL;
    }

    const char *source =
        bot->character_name != NULL ? bot->character_name : bot->player_uuid;

    if (source == NULL) {
        return NULL;
    }

    return mano_net_str_dup(source, strlen(source));
}

mano_string_list_t mano_bot_preset_names(const mano_server_bot_t *bot) {
    mano_string_list_t names = {0};

    if (bot == NULL) {
        return names;
    }

    for (size_t index = 0U; index < bot->parsed.presets.count; ++index) {
        const char *name = bot->parsed.presets.items[index].name;

        if (name != NULL && name[0] != '\0') {
            MANO_NET_LIST_PUSH(&names, mano_net_str_dup(name, strlen(name)));
        }
    }

    return names;
}

mano_bot_reply_speech_t
mano_bot_reply_speech_resolve(const mano_server_bot_t *bot, const char *text,
                              size_t text_size, uint32_t utterance,
                              int32_t scene) {
    mano_bot_reply_speech_t speech;
    memset(&speech, 0, sizeof(speech));

    if (bot == NULL || text == NULL || text_size == 0U) {
        return speech;
    }

    const size_t spoken = mano_bot_spoken_text(text, text_size);

    if (spoken == 0U) {
        return speech;
    }

    speech.text = mano_net_str_dup(text, spoken);
    speech.has_scene = scene >= 0;
    speech.scene = scene;
    speech.tone = bot->tone;
    speech.voiced = utterance != 0U;
    return speech;
}
