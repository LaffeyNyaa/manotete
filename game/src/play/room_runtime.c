#include "manotete/game/play/room_runtime.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/game/play/room.h"

static void expression_destroy(mano_expression_t *expression) {
    free(expression->name);
    free(expression->sprite);
    expression->name = NULL;
    expression->sprite = NULL;
}

static void preset_destroy(mano_preset_t *preset) {
    free(preset->name);
    free(preset->text);
    free(preset->voice);
    preset->name = NULL;
    preset->text = NULL;
    preset->voice = NULL;
}

static void character_destroy(mano_play_character_t *character) {
    free(character->id);
    free(character->name);
    free(character->voice_rel);
    free(character->fish_audio_voice);
    free(character->voice);
    character->id = NULL;
    character->name = NULL;
    character->voice_rel = NULL;
    character->fish_audio_voice = NULL;
    character->voice = NULL;

    for (size_t i = 0; i < character->expressions.count; ++i) {
        expression_destroy(&character->expressions.items[i]);
    }

    free(character->expressions.items);
    character->expressions.items = NULL;
    character->expressions.count = 0;
    character->expressions.capacity = 0;

    for (size_t i = 0; i < character->terms.count; ++i) {
        free(character->terms.items[i].source);
        free(character->terms.items[i].target);
    }

    free(character->terms.items);
    character->terms.items = NULL;
    character->terms.count = 0;
    character->terms.capacity = 0;

    for (size_t i = 0; i < character->presets.count; ++i) {
        preset_destroy(&character->presets.items[i]);
    }

    free(character->presets.items);
    character->presets.items = NULL;
    character->presets.count = 0;
    character->presets.capacity = 0;
}

static bool grow_items(void **items, size_t *capacity, size_t element_size) {
    const size_t next = *capacity == 0U ? 4U : *capacity * 2U;
    void *block = realloc(*items, next * element_size);

    if (block == NULL) {
        return false;
    }

    memset((char *)block + *capacity * element_size, 0,
           (next - *capacity) * element_size);

    *items = block;
    *capacity = next;
    return true;
}

mano_status_t mano_play_set_text(char **slot, const char *text,
                                 size_t text_size) {
    if (slot == NULL || (text == NULL && text_size != 0U)) {
        return MANO_ERR_INVALID;
    }

    if (text == NULL || text_size == 0U) {
        free(*slot);
        *slot = NULL;
        return MANO_OK;
    }

    char *copy = malloc(text_size + 1U);

    if (copy == NULL) {
        return MANO_ERR_ALLOC;
    }

    memcpy(copy, text, text_size);
    copy[text_size] = '\0';
    free(*slot);
    *slot = copy;
    return MANO_OK;
}

mano_status_t mano_play_text_list_push(mano_play_text_list_t *list,
                                       const char *text, size_t text_size) {
    if (list == NULL || (text == NULL && text_size != 0U)) {
        return MANO_ERR_INVALID;
    }

    if (list->count == list->capacity &&
        !grow_items((void **)&list->items, &list->capacity, sizeof(char *))) {
        return MANO_ERR_ALLOC;
    }

    char *copy = NULL;
    const mano_status_t status = mano_play_set_text(&copy, text, text_size);

    if (status != MANO_OK) {
        return status;
    }

    list->items[list->count++] = copy;
    return MANO_OK;
}

mano_status_t mano_play_uint32_list_push(mano_play_uint32_list_t *list,
                                         uint32_t value) {
    if (list == NULL) {
        return MANO_ERR_INVALID;
    }

    if (list->count == list->capacity &&
        !grow_items((void **)&list->items, &list->capacity, sizeof(uint32_t))) {
        return MANO_ERR_ALLOC;
    }

    list->items[list->count++] = value;
    return MANO_OK;
}

mano_status_t mano_play_size_list_push(mano_play_size_list_t *list,
                                       size_t value) {
    if (list == NULL) {
        return MANO_ERR_INVALID;
    }

    if (list->count == list->capacity &&
        !grow_items((void **)&list->items, &list->capacity, sizeof(size_t))) {
        return MANO_ERR_ALLOC;
    }

    list->items[list->count++] = value;
    return MANO_OK;
}

void mano_play_text_list_destroy(mano_play_text_list_t *list) {
    if (list == NULL) {
        return;
    }

    for (size_t i = 0; i < list->count; ++i) {
        free(list->items[i]);
    }

    free(list->items);
    list->items = NULL;
    list->count = 0;
    list->capacity = 0;
}

void mano_play_player_destroy(mano_play_player_t *player) {
    if (player == NULL) {
        return;
    }

    character_destroy(&player->character);
}

void mano_play_player_assign(mano_play_player_t *target,
                             const mano_play_player_t *source) {
    if (target == NULL || source == NULL) {
        return;
    }

    if (target == source) {
        return;
    }

    character_destroy(&target->character);
    *target = *source;
    memset(&target->character, 0, sizeof(target->character));

    const mano_play_character_t *from = &source->character;
    mano_play_character_t *to = &target->character;

    to->gender = from->gender;
    to->humanoid = from->humanoid;
    to->speech_language = from->speech_language;
    to->loaded = from->loaded;
    memcpy(to->color, from->color, sizeof(to->color));

    (void)mano_play_set_text(&to->id, from->id,
                             from->id != NULL ? strlen(from->id) : 0U);

    (void)mano_play_set_text(&to->name, from->name,
                             from->name != NULL ? strlen(from->name) : 0U);

    (void)mano_play_set_text(&to->voice_rel, from->voice_rel,
                             from->voice_rel != NULL ? strlen(from->voice_rel)
                                                     : 0U);

    (void)mano_play_set_text(
        &to->fish_audio_voice, from->fish_audio_voice,
        from->fish_audio_voice != NULL ? strlen(from->fish_audio_voice) : 0U);

    (void)mano_play_set_text(&to->voice, from->voice,
                             from->voice != NULL ? strlen(from->voice) : 0U);

    for (size_t i = 0; i < from->expressions.count; ++i) {
        if (to->expressions.count == to->expressions.capacity &&
            !grow_items((void **)&to->expressions.items,
                        &to->expressions.capacity, sizeof(mano_expression_t))) {
            break;
        }

        const mano_expression_t *item = &from->expressions.items[i];

        mano_expression_t *copy =
            &to->expressions.items[to->expressions.count++];

        copy->non_humanoid = item->non_humanoid;

        (void)mano_play_set_text(&copy->name, item->name,
                                 item->name != NULL ? strlen(item->name) : 0U);

        (void)mano_play_set_text(&copy->sprite, item->sprite,
                                 item->sprite != NULL ? strlen(item->sprite)
                                                      : 0U);
    }

    for (size_t i = 0; i < from->terms.count; ++i) {
        if (to->terms.count == to->terms.capacity &&
            !grow_items((void **)&to->terms.items, &to->terms.capacity,
                        sizeof(mano_story_term_t))) {
            break;
        }

        const mano_story_term_t *item = &from->terms.items[i];
        mano_story_term_t *copy = &to->terms.items[to->terms.count++];

        (void)mano_play_set_text(&copy->source, item->source,
                                 item->source != NULL ? strlen(item->source)
                                                      : 0U);

        (void)mano_play_set_text(&copy->target, item->target,
                                 item->target != NULL ? strlen(item->target)
                                                      : 0U);
    }

    for (size_t i = 0; i < from->presets.count; ++i) {
        if (to->presets.count == to->presets.capacity &&
            !grow_items((void **)&to->presets.items, &to->presets.capacity,
                        sizeof(mano_preset_t))) {
            break;
        }

        const mano_preset_t *item = &from->presets.items[i];
        mano_preset_t *copy = &to->presets.items[to->presets.count++];

        (void)mano_play_set_text(&copy->name, item->name,
                                 item->name != NULL ? strlen(item->name) : 0U);

        (void)mano_play_set_text(&copy->text, item->text,
                                 item->text != NULL ? strlen(item->text) : 0U);

        (void)mano_play_set_text(&copy->voice, item->voice,
                                 item->voice != NULL ? strlen(item->voice)
                                                     : 0U);
    }
}

void mano_play_room_runtime_copy_runtime(mano_play_player_t *target,
                                         const mano_play_player_t *old_players,
                                         size_t old_count) {
    if (target == NULL) {
        return;
    }

    for (size_t i = 0; i < old_count; ++i) {
        const mano_play_player_t *old = &old_players[i];

        if (old->info.id != target->info.id) {
            continue;
        }

        mano_play_player_assign(target, old);
        target->info = old->info;

        if (old->info.expression != target->info.expression &&
            target->character.loaded &&
            target->character.expressions.count > 0U) {
            target->has_previous_expression = true;
            target->previous_expression = old->info.expression;
            target->expression_fade = 0.0F;
        }

        return;
    }
}
