#include "manotete/game/net/session_load_character.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text.h"
#include "manotete/game/net/character_json.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/session.h"
#include "manotete/game/net/session_context.h"
#include "manotete/game/net/session_private.h"

#define MANO_SESSION_MAX_PRESETS 32U

void mano_session_apply_character_json(mano_play_player_t *player,
                                       const mano_character_json_t *parsed) {
    if (player == NULL || parsed == NULL) {
        return;
    }

    mano_play_character_t *character = &player->character;

    if (character->id == NULL) {
        character->id = mano_net_str_dup(
            player->info.character_id,
            mano_text_length(player->info.character_id,
                             sizeof(player->info.character_id)));
    }

    if (character->name == NULL) {
        character->name = mano_net_str_dup(
            player->info.character_name,
            mano_text_length(player->info.character_name,
                             sizeof(player->info.character_name)));
    }

    memcpy(character->color, player->info.color, sizeof(character->color));
    character->loaded = true;

    if (parsed->name != NULL) {
        (void)mano_net_str_set(&character->name, parsed->name,
                               strlen(parsed->name));
    }

    if (parsed->has_color) {
        for (size_t index = 0U; index < 3U; ++index) {
            if (parsed->color.present[index]) {
                character->color[index] = parsed->color.value[index];
            }
        }
    }

    if (parsed->has_gender) {
        character->gender = parsed->gender;
    }

    if (parsed->has_humanoid) {
        character->humanoid = parsed->humanoid;
    }

    if (parsed->has_speech_language) {
        character->speech_language = parsed->speech_language;
    }

    if (parsed->fish_audio_voice != NULL) {
        (void)mano_net_str_set(&character->fish_audio_voice,
                               parsed->fish_audio_voice,
                               strlen(parsed->fish_audio_voice));
    }

    if (parsed->voice != NULL && parsed->voice[0] != '\0') {
        (void)mano_net_str_set(&character->voice_rel, parsed->voice,
                               strlen(parsed->voice));
    }
}

void mano_session_apply_character_parts(mano_play_player_t *player,
                                        const mano_character_json_t *parsed) {
    if (player == NULL || parsed == NULL) {
        return;
    }

    mano_play_character_t *character = &player->character;
    MANO_NET_LIST_DESTROY(&character->expressions);
    MANO_NET_LIST_RESERVE(&character->expressions, parsed->expressions.count);

    for (size_t index = 0U; index < parsed->expressions.count; ++index) {
        const mano_character_expression_json_t *src =
            &parsed->expressions.items[index];

        if (src->name == NULL || src->sprite == NULL) {
            continue;
        }

        mano_expression_t entry;
        memset(&entry, 0, sizeof(entry));
        entry.name = mano_net_str_dup(src->name, strlen(src->name));
        entry.sprite = mano_net_str_dup(src->sprite, strlen(src->sprite));

        entry.non_humanoid =
            src->has_non_humanoid ? src->non_humanoid : !character->humanoid;

        if (entry.name != NULL && entry.sprite != NULL) {
            MANO_NET_LIST_PUSH(&character->expressions, entry);
        } else {
            free(entry.name);
            free(entry.sprite);
        }
    }

    MANO_NET_LIST_DESTROY(&character->presets);
    MANO_NET_LIST_RESERVE(&character->presets, parsed->presets.count);

    for (size_t index = 0U; index < parsed->presets.count &&
                            character->presets.count < MANO_SESSION_MAX_PRESETS;
         ++index) {
        const mano_character_preset_json_t *src = &parsed->presets.items[index];

        if (src->text == NULL) {
            continue;
        }

        mano_preset_t entry;
        memset(&entry, 0, sizeof(entry));
        entry.text = mano_net_str_dup(src->text, strlen(src->text));

        entry.name = src->name != NULL
                         ? mano_net_str_dup(src->name, strlen(src->name))
                         : NULL;

        entry.voice = src->voice != NULL
                          ? mano_net_str_dup(src->voice, strlen(src->voice))
                          : NULL;

        if (entry.text != NULL) {
            MANO_NET_LIST_PUSH(&character->presets, entry);
        } else {
            free(entry.name);
            free(entry.voice);
        }
    }

    MANO_NET_LIST_DESTROY(&character->terms);
    MANO_NET_LIST_RESERVE(&character->terms, parsed->terms.count);

    for (size_t index = 0U; index < parsed->terms.count; ++index) {
        const mano_story_term_t *src = &parsed->terms.items[index];

        if (src->source == NULL || src->target == NULL) {
            continue;
        }

        mano_story_term_t entry;
        memset(&entry, 0, sizeof(entry));
        entry.source = mano_net_str_dup(src->source, strlen(src->source));
        entry.target = mano_net_str_dup(src->target, strlen(src->target));

        if (entry.source != NULL && entry.target != NULL) {
            MANO_NET_LIST_PUSH(&character->terms, entry);
        } else {
            free(entry.source);
            free(entry.target);
        }
    }
}

mano_status_t mano_session_character_load(mano_session_t *session,
                                          mano_play_player_t *player,
                                          const char *text, size_t size) {
    if (session == NULL || player == NULL || text == NULL) {
        return MANO_ERR_IO;
    }

    const size_t id_size = mano_text_length(player->info.character_id,
                                            sizeof(player->info.character_id));

    if (id_size == 0U) {
        return MANO_ERR_IO;
    }

    if (player->character.loaded && player->character.id != NULL &&
        mano_net_text_equal(player->character.id, strlen(player->character.id),
                            player->info.character_id, id_size)) {
        return MANO_OK;
    }

    mano_character_json_t parsed;
    memset(&parsed, 0, sizeof(parsed));

    if (mano_parse_character_json(text, size, &parsed) != MANO_OK) {
        mano_character_json_destroy(&parsed);
        return MANO_ERR_IO;
    }

    (void)mano_net_str_set(&player->character.id, player->info.character_id,
                           id_size);

    (void)mano_net_str_set(&player->character.name, "", 0U);
    player->character.loaded = true;
    mano_session_apply_character_json(player, &parsed);
    mano_session_apply_character_parts(player, &parsed);
    mano_character_json_destroy(&parsed);
    return MANO_OK;
}

void mano_session_resolve_character(mano_session_t *session,
                                    mano_play_player_t *player) {
    if (session == NULL || player == NULL) {
        return;
    }

    const uint32_t owner = player->info.resource_owner;
    mano_play_character_t *character = &player->character;
    bool ready = false;

    for (size_t index = 0U; index < character->expressions.count; ++index) {
        mano_expression_t *expr = &character->expressions.items[index];

        if (expr->sprite == NULL || expr->sprite[0] == '\0') {
            continue;
        }

        if (expr->name == NULL || expr->name[0] == '\0') {
            expr->name = expr->sprite;
        }
    }

    for (size_t index = 0U; index < character->expressions.count; ++index) {
        const mano_expression_t *expr = &character->expressions.items[index];

        if (expr->sprite == NULL || expr->sprite[0] == '\0') {
            continue;
        }

        char *resolved = mano_session_private_resource_path(
            session, owner, expr->sprite, strlen(expr->sprite));

        if (resolved != NULL) {
            free(character->expressions.items[index].sprite);
            character->expressions.items[index].sprite = resolved;
            ready = true;
        }
    }

    if (character->voice_rel != NULL && character->voice_rel[0] != '\0' &&
        character->voice == NULL) {
        character->voice = mano_session_private_resource_path(
            session, owner, character->voice_rel, strlen(character->voice_rel));
    }

    for (size_t index = 0U; index < character->presets.count; ++index) {
        mano_preset_t *preset = &character->presets.items[index];

        if (preset->voice != NULL && preset->voice[0] != '\0') {
            char *resolved = mano_session_private_resource_path(
                session, owner, preset->voice, strlen(preset->voice));

            if (resolved != NULL) {
                free(preset->voice);
                preset->voice = resolved;
            }
        }
    }

    (void)ready;
}
