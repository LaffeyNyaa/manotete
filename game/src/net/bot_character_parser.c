#include "manotete/game/net/bot_character_parser.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/game/net/character_json.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/protocol_core.h"

void mano_bot_character_data_destroy(mano_bot_character_data_t *parsed) {
    if (parsed == NULL) {
        return;
    }

    mano_net_str_clear(&parsed->id);
    mano_net_str_clear(&parsed->name);
    mano_net_str_clear(&parsed->voice_rel);
    mano_net_str_clear(&parsed->fish_audio_voice);
    mano_net_str_clear(&parsed->persona);

    for (size_t index = 0U; index < parsed->expressions.count; ++index) {
        free(parsed->expressions.items[index].name);
        free(parsed->expressions.items[index].rel);
    }

    MANO_NET_LIST_DESTROY(&parsed->expressions);

    for (size_t index = 0U; index < parsed->presets.count; ++index) {
        free(parsed->presets.items[index].name);
        free(parsed->presets.items[index].text);
        free(parsed->presets.items[index].voice_rel);
    }

    MANO_NET_LIST_DESTROY(&parsed->presets);

    mano_net_str_list_destroy(parsed->sprite_rels.items,
                              parsed->sprite_rels.count);

    parsed->sprite_rels.items = NULL;
    parsed->sprite_rels.count = 0U;
    parsed->sprite_rels.capacity = 0U;
}

bool mano_bot_parse_character(mano_bot_character_data_t *parsed,
                              const char *text, size_t size) {
    if (parsed == NULL || text == NULL) {
        return false;
    }

    mano_character_json_t source;
    memset(&source, 0, sizeof(source));

    if (!mano_parse_character_json(text, size, &source)) {
        mano_character_json_destroy(&source);
        return false;
    }

    mano_bot_character_data_destroy(parsed);
    memset(parsed, 0, sizeof(*parsed));

    if (source.name != NULL) {
        mano_net_str_set(&parsed->name, source.name, strlen(source.name));
    }

    if (source.has_color) {
        for (size_t channel = 0U; channel < 3U; ++channel) {
            if (source.color.present[channel]) {
                parsed->color[channel] = source.color.value[channel];
            }
        }
    }

    if (source.persona != NULL) {
        mano_net_str_set(&parsed->persona, source.persona,
                         strlen(source.persona));
    }

    if (source.has_gender) {
        parsed->gender = (uint8_t)source.gender;
    }

    parsed->humanoid = source.has_humanoid ? source.humanoid : true;

    if (source.has_speech_language) {
        parsed->speech_language = (uint8_t)source.speech_language;
    }

    if (source.fish_audio_voice != NULL) {
        mano_net_str_set(&parsed->fish_audio_voice, source.fish_audio_voice,
                         strlen(source.fish_audio_voice));
    }

    if (source.voice != NULL) {
        mano_net_str_set(&parsed->voice_rel, source.voice,
                         strlen(source.voice));
    }

    const bool legacy_non_humanoid = !parsed->humanoid;

    for (size_t index = 0U; index < source.expressions.count; ++index) {
        const mano_character_expression_json_t *item =
            &source.expressions.items[index];

        char *rel = mano_net_str_dup(
            item->sprite, item->sprite != NULL ? strlen(item->sprite) : 0U);

        if (rel == NULL) {
            break;
        }

        MANO_NET_LIST_PUSH(&parsed->sprite_rels, rel);

        mano_bot_expression_data_t expression;
        memset(&expression, 0, sizeof(expression));

        expression.name = mano_net_str_dup(
            item->name, item->name != NULL ? strlen(item->name) : 0U);

        expression.rel = rel;

        expression.non_humanoid =
            item->has_non_humanoid ? item->non_humanoid : legacy_non_humanoid;

        MANO_NET_LIST_PUSH(&parsed->expressions, expression);
    }

    // A bot may only be offered the presets it can name, capped like the
    // character editor and a client's own load.
    for (size_t index = 0U; index < source.presets.count; ++index) {
        const mano_character_preset_json_t *item = &source.presets.items[index];

        if (item->name == NULL || item->name[0] == '\0' || item->text == NULL ||
            item->text[0] == '\0' ||
            parsed->presets.count >= MANO_MAX_PRESETS) {
            continue;
        }

        mano_bot_preset_data_t preset;
        memset(&preset, 0, sizeof(preset));
        preset.name = mano_net_str_dup(item->name, strlen(item->name));
        preset.text = mano_net_str_dup(item->text, strlen(item->text));

        if (item->voice != NULL) {
            preset.voice_rel =
                mano_net_str_dup(item->voice, strlen(item->voice));
        }

        MANO_NET_LIST_PUSH(&parsed->presets, preset);
    }

    // The sprite_rels list shares expression.rel pointers; keep them alive
    // independently so freeing either list cannot leave a dangling pointer.
    for (size_t index = 0U; index < parsed->sprite_rels.count; ++index) {
        char *copy =
            mano_net_str_dup(parsed->sprite_rels.items[index],
                             parsed->sprite_rels.items[index] != NULL
                                 ? strlen(parsed->sprite_rels.items[index])
                                 : 0U);

        free(parsed->sprite_rels.items[index]);
        parsed->sprite_rels.items[index] = copy;
    }

    mano_character_json_destroy(&source);
    return true;
}
