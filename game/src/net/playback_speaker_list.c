#include "manotete/game/net/playback_speaker_list.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/game/net/net_collections.h"

uint32_t mano_playback_speaker_index(mano_playback_speaker_list_t *speakers,
                                     const void *store,
                                     const mano_character_t *source) {
    if (speakers == NULL || source == NULL) {
        return 0U;
    }

    for (size_t index = 0U; index < speakers->count; ++index) {
        if (speakers->items[index].id != NULL && source->id != NULL &&
            strcmp(speakers->items[index].id, source->id) == 0) {
            return (uint32_t)index;
        }
    }

    mano_play_character_t runtime;
    memset(&runtime, 0, sizeof(runtime));

    runtime.id = mano_net_str_dup(source->id,
                                  source->id != NULL ? strlen(source->id) : 0U);

    runtime.name = mano_net_str_dup(
        source->name, source->name != NULL ? strlen(source->name) : 0U);

    memcpy(runtime.color, source->color, sizeof(runtime.color));
    runtime.gender = source->gender;
    runtime.humanoid = source->humanoid;
    runtime.speech_language = source->speech_language;

    runtime.voice_rel = mano_net_str_dup(
        source->voice, source->voice != NULL ? strlen(source->voice) : 0U);

    runtime.fish_audio_voice = mano_net_str_dup(
        source->fish_audio_voice, source->fish_audio_voice != NULL
                                      ? strlen(source->fish_audio_voice)
                                      : 0U);

    runtime.loaded = true;

    (void)store;
    MANO_NET_LIST_PUSH(speakers, runtime);
    return (uint32_t)(speakers->count - 1U);
}
