#include "manotete/game/data/character.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/data/list.h"
#include "manotete/game/data/model_types.h"
#include "manotete/game/data/text.h"

// Releases the owned strings of one expression.
static void expression_destroy(mano_expression_t *item) {
    mano_text_release(&item->name);
    mano_text_release(&item->sprite);
    item->non_humanoid = false;
}

static void term_destroy(mano_story_term_t *item) {
    mano_text_release(&item->source);
    mano_text_release(&item->target);
}

static void preset_destroy(mano_preset_t *item) {
    mano_text_release(&item->name);
    mano_text_release(&item->text);
    mano_text_release(&item->voice);
}

static mano_status_t expression_clone(const mano_expression_t *source,
                                      mano_expression_t *out) {
    *out = (mano_expression_t){NULL, NULL, source->non_humanoid};

    mano_status_t status = mano_text_clone(source->name, &out->name);

    if (status == MANO_OK) {
        status = mano_text_clone(source->sprite, &out->sprite);
    }

    if (status != MANO_OK) {
        expression_destroy(out);
    }

    return status;
}

static mano_status_t term_clone(const mano_story_term_t *source,
                                mano_story_term_t *out) {
    *out = (mano_story_term_t){NULL, NULL};

    mano_status_t status = mano_text_clone(source->source, &out->source);

    if (status == MANO_OK) {
        status = mano_text_clone(source->target, &out->target);
    }

    if (status != MANO_OK) {
        term_destroy(out);
    }

    return status;
}

static mano_status_t preset_clone(const mano_preset_t *source,
                                  mano_preset_t *out) {
    *out = (mano_preset_t){NULL, NULL, NULL};

    mano_status_t status = mano_text_clone(source->name, &out->name);

    if (status == MANO_OK) {
        status = mano_text_clone(source->text, &out->text);
    }

    if (status == MANO_OK) {
        status = mano_text_clone(source->voice, &out->voice);
    }

    if (status != MANO_OK) {
        preset_destroy(out);
    }

    return status;
}

// Releases every entry of `list` with `destroy`, then the block itself.
static void expression_list_release(mano_expression_list_t *list) {
    for (size_t index = 0U; index < list->count; ++index) {
        expression_destroy(&list->items[index]);
    }

    free(list->items);
    *list = (mano_expression_list_t){NULL, 0U, 0U};
}

static void term_list_release(mano_story_term_list_t *list) {
    for (size_t index = 0U; index < list->count; ++index) {
        term_destroy(&list->items[index]);
    }

    free(list->items);
    *list = (mano_story_term_list_t){NULL, 0U, 0U};
}

static void preset_list_release(mano_preset_list_t *list) {
    for (size_t index = 0U; index < list->count; ++index) {
        preset_destroy(&list->items[index]);
    }

    free(list->items);
    *list = (mano_preset_list_t){NULL, 0U, 0U};
}

mano_status_t mano_character_init(mano_character_t *out) {
    if (out == NULL) {
        return MANO_ERR_INVALID;
    }

    *out = (mano_character_t){0};
    out->humanoid = true;
    out->speech_language = MANO_TTS_LANGUAGE_ORIGINAL;
    out->gender = MANO_GENDER_FEMALE;
    return MANO_OK;
}

void mano_character_destroy(mano_character_t *character) {
    if (character == NULL) {
        return;
    }

    mano_text_release(&character->id);
    mano_text_release(&character->name);
    mano_text_release(&character->voice);
    mano_text_release(&character->fish_audio_voice);
    mano_text_release(&character->persona);

    expression_list_release(&character->expressions);
    term_list_release(&character->terms);
    preset_list_release(&character->presets);

    *character = (mano_character_t){0};
    character->humanoid = true;
}

mano_status_t mano_character_clone(const mano_character_t *source,
                                   mano_character_t *out) {
    if (source == NULL || out == NULL) {
        return MANO_ERR_INVALID;
    }

    (void)mano_character_init(out);
    out->color[0] = source->color[0];
    out->color[1] = source->color[1];
    out->color[2] = source->color[2];
    out->gender = source->gender;
    out->humanoid = source->humanoid;
    out->speech_language = source->speech_language;

    mano_status_t status = mano_text_clone(source->id, &out->id);

    if (status == MANO_OK) {
        status = mano_text_clone(source->name, &out->name);
    }

    if (status == MANO_OK) {
        status = mano_text_clone(source->voice, &out->voice);
    }

    if (status == MANO_OK) {
        status =
            mano_text_clone(source->fish_audio_voice, &out->fish_audio_voice);
    }

    if (status == MANO_OK) {
        status = mano_text_clone(source->persona, &out->persona);
    }

    if (status == MANO_OK) {
        status = mano_list_reserve(
            (void **)&out->expressions.items, &out->expressions.capacity,
            source->expressions.count, sizeof(mano_expression_t));
    }

    for (size_t index = 0U;
         status == MANO_OK && index < source->expressions.count; ++index) {
        mano_expression_t copy = {NULL, NULL, false};

        status = expression_clone(&source->expressions.items[index], &copy);

        if (status == MANO_OK) {
            out->expressions.items[out->expressions.count] = copy;
            out->expressions.count += 1U;
        }
    }

    if (status == MANO_OK) {
        status =
            mano_list_reserve((void **)&out->terms.items, &out->terms.capacity,
                              source->terms.count, sizeof(mano_story_term_t));
    }

    for (size_t index = 0U; status == MANO_OK && index < source->terms.count;
         ++index) {
        mano_story_term_t copy = {NULL, NULL};

        status = term_clone(&source->terms.items[index], &copy);

        if (status == MANO_OK) {
            out->terms.items[out->terms.count] = copy;
            out->terms.count += 1U;
        }
    }

    if (status == MANO_OK) {
        status = mano_list_reserve(
            (void **)&out->presets.items, &out->presets.capacity,
            source->presets.count, sizeof(mano_preset_t));
    }

    for (size_t index = 0U; status == MANO_OK && index < source->presets.count;
         ++index) {
        mano_preset_t copy = {NULL, NULL, NULL};

        status = preset_clone(&source->presets.items[index], &copy);

        if (status == MANO_OK) {
            out->presets.items[out->presets.count] = copy;
            out->presets.count += 1U;
        }
    }

    if (status != MANO_OK) {
        mano_character_destroy(out);
    }

    return status;
}

mano_expression_t *mano_character_expression_add(mano_character_t *character,
                                                 const char *name,
                                                 size_t name_size,
                                                 const char *sprite,
                                                 size_t sprite_size) {
    if (character == NULL ||
        mano_list_reserve((void **)&character->expressions.items,
                          &character->expressions.capacity,
                          character->expressions.count + 1U,
                          sizeof(mano_expression_t)) != MANO_OK) {
        return NULL;
    }

    mano_expression_t added = {NULL, NULL, false};
    mano_status_t status = mano_text_copy(name, name_size, &added.name);

    if (status == MANO_OK) {
        status = mano_text_copy(sprite, sprite_size, &added.sprite);
    }

    if (status != MANO_OK) {
        expression_destroy(&added);
        return NULL;
    }

    character->expressions.items[character->expressions.count] = added;
    character->expressions.count += 1U;
    return &character->expressions.items[character->expressions.count - 1U];
}

mano_status_t mano_character_expression_remove(mano_character_t *character,
                                               size_t index) {
    if (character == NULL || index >= character->expressions.count) {
        return MANO_ERR_INVALID;
    }

    expression_destroy(&character->expressions.items[index]);

    mano_list_remove_at(character->expressions.items,
                        &character->expressions.count, index,
                        sizeof(mano_expression_t));

    return MANO_OK;
}

void mano_character_expression_move(mano_character_t *character, size_t from,
                                    size_t to) {
    if (character == NULL) {
        return;
    }

    const size_t count = character->expressions.count;

    if (from >= count || to >= count || from == to) {
        return;
    }

    mano_expression_t *items = character->expressions.items;
    const mano_expression_t moved = items[from];

    if (from < to) {
        memmove(&items[from], &items[from + 1U], (to - from) * sizeof(*items));
    } else {
        memmove(&items[to + 1U], &items[to], (from - to) * sizeof(*items));
    }

    items[to] = moved;
}

mano_story_term_t *mano_character_term_add(mano_character_t *character) {
    if (character == NULL || character->terms.count >= MANO_TERM_CAPACITY) {
        return NULL;
    }

    if (mano_list_reserve((void **)&character->terms.items,
                          &character->terms.capacity,
                          character->terms.count + 1U,
                          sizeof(mano_story_term_t)) != MANO_OK) {
        return NULL;
    }

    character->terms.items[character->terms.count] =
        (mano_story_term_t){NULL, NULL};

    character->terms.count += 1U;
    return &character->terms.items[character->terms.count - 1U];
}

mano_status_t mano_character_term_remove(mano_character_t *character,
                                         size_t index) {
    if (character == NULL || index >= character->terms.count) {
        return MANO_ERR_INVALID;
    }

    term_destroy(&character->terms.items[index]);

    mano_list_remove_at(character->terms.items, &character->terms.count, index,
                        sizeof(mano_story_term_t));

    return MANO_OK;
}

mano_preset_t *mano_character_preset_add(mano_character_t *character) {
    if (character == NULL || character->presets.count >= MANO_MAX_PRESETS) {
        return NULL;
    }

    if (mano_list_reserve(
            (void **)&character->presets.items, &character->presets.capacity,
            character->presets.count + 1U, sizeof(mano_preset_t)) != MANO_OK) {
        return NULL;
    }

    character->presets.items[character->presets.count] =
        (mano_preset_t){NULL, NULL, NULL};

    character->presets.count += 1U;
    return &character->presets.items[character->presets.count - 1U];
}

mano_status_t mano_character_preset_remove(mano_character_t *character,
                                           size_t index) {
    if (character == NULL || index >= character->presets.count) {
        return MANO_ERR_INVALID;
    }

    preset_destroy(&character->presets.items[index]);

    mano_list_remove_at(character->presets.items, &character->presets.count,
                        index, sizeof(mano_preset_t));

    return MANO_OK;
}

mano_expression_t *mano_character_expression_at(mano_character_t *character,
                                                size_t index) {
    if (character == NULL || index >= character->expressions.count) {
        return NULL;
    }

    return &character->expressions.items[index];
}

const mano_expression_t *
mano_character_expression_const_at(const mano_character_t *character,
                                   size_t index) {
    if (character == NULL || index >= character->expressions.count) {
        return NULL;
    }

    return &character->expressions.items[index];
}

mano_story_term_t *mano_character_term_at(mano_character_t *character,
                                          size_t index) {
    if (character == NULL || index >= character->terms.count) {
        return NULL;
    }

    return &character->terms.items[index];
}

const mano_story_term_t *
mano_character_term_const_at(const mano_character_t *character, size_t index) {
    if (character == NULL || index >= character->terms.count) {
        return NULL;
    }

    return &character->terms.items[index];
}

mano_preset_t *mano_character_preset_at(mano_character_t *character,
                                        size_t index) {
    if (character == NULL || index >= character->presets.count) {
        return NULL;
    }

    return &character->presets.items[index];
}

const mano_preset_t *
mano_character_preset_const_at(const mano_character_t *character,
                               size_t index) {
    if (character == NULL || index >= character->presets.count) {
        return NULL;
    }

    return &character->presets.items[index];
}

size_t mano_character_expression_count(const mano_character_t *character) {
    return character != NULL ? character->expressions.count : 0U;
}

size_t mano_character_term_count(const mano_character_t *character) {
    return character != NULL ? character->terms.count : 0U;
}

size_t mano_character_preset_count(const mano_character_t *character) {
    return character != NULL ? character->presets.count : 0U;
}
