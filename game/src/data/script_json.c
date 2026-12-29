#include "manotete/game/data/script_json.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/json.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/game/data/json_fields.h"
#include "manotete/game/data/list.h"
#include "manotete/game/data/script_types.h"
#include "manotete/game/data/text.h"
#include "manotete/game/data/tone.h"

#define MANO_JSON_FIELD(key) key, sizeof(key) - 1U

static bool set_child(mano_json_t *object, const char *key, size_t key_size,
                      mano_json_t *child) {
    if (child == NULL ||
        mano_json_set(object, key, key_size, child) != MANO_OK) {
        mano_json_destroy(child);
        return false;
    }

    return true;
}

static bool set_string(mano_json_t *object, const char *key, size_t key_size,
                       const char *text) {
    return set_child(object, key, key_size,
                     mano_json_create_string(text != NULL ? text : "",
                                             text != NULL ? strlen(text) : 0U));
}

static bool set_bool(mano_json_t *object, const char *key, size_t key_size,
                     bool value) {
    return set_child(object, key, key_size, mano_json_create_bool(value));
}

static bool set_number(mano_json_t *object, const char *key, size_t key_size,
                       double value) {
    return set_child(object, key, key_size, mano_json_create_number(value));
}

static void release_actors(mano_script_actor_list_t *actors) {
    for (size_t index = 0U; index < actors->count; ++index) {
        free(actors->items[index].character_id);
        free(actors->items[index].expression);
    }

    free(actors->items);
    *actors = (mano_script_actor_list_t){NULL, 0U, 0U};
}

static void release_line(mano_script_line_t *line) {
    free(line->text);
    free(line->speaker);
    free(line->spoken_text);
    free(line->voice);
    free(line->music_id);
    release_actors(&line->actors);
    *line = (mano_script_line_t){0};
}

mano_status_t mano_script_json_line_from_json(const mano_json_t *line_item,
                                              mano_script_line_t *out) {
    if (line_item == NULL || out == NULL) {
        return MANO_ERR_INVALID;
    }

    if (mano_json_get(line_item, "tone", sizeof("tone") - 1U) != NULL) {
        int64_t tone = 0;

        if (mano_json_fields_read_integer(line_item, MANO_JSON_FIELD("tone"),
                                          &tone) &&
            tone >= 0 && tone < (int64_t)MANO_TTS_TONE_COUNT) {
            out->tone = (mano_tts_tone_t)tone;
        }
    }

    const bool ok =
        mano_json_fields_read_string(line_item, MANO_JSON_FIELD("text"),
                                     &out->text) &&
        mano_json_fields_read_string(line_item, MANO_JSON_FIELD("music_id"),
                                     &out->music_id) &&
        mano_json_fields_read_string(line_item, MANO_JSON_FIELD("speaker"),
                                     &out->speaker) &&
        mano_json_fields_read_string(line_item, MANO_JSON_FIELD("spoken_text"),
                                     &out->spoken_text) &&
        mano_json_fields_read_string(line_item, MANO_JSON_FIELD("voice"),
                                     &out->voice) &&
        mano_json_fields_read_boolean(line_item, MANO_JSON_FIELD("voice_ready"),
                                      &out->voice_ready);

    if (!ok) {
        release_line(out);
        return MANO_ERR_PARSE;
    }

    return MANO_OK;
}

mano_status_t mano_script_json_actors_from_json(const mano_json_t *line_item,
                                                mano_script_actor_list_t *out) {
    if (line_item == NULL || out == NULL) {
        return MANO_ERR_INVALID;
    }

    mano_script_actor_list_t actors = {NULL, 0U, 0U};

    const mano_json_t *items =
        mano_json_get(line_item, MANO_JSON_FIELD("actors"));

    if (items != NULL && items->kind == MANO_JSON_ARRAY) {
        for (const mano_json_t *node = items->child; node != NULL;
             node = node->next) {
            if (actors.count >= MANO_SCRIPT_ACTOR_LIMIT) {
                break;
            }

            if (node->kind != MANO_JSON_OBJECT) {
                continue;
            }

            char *character_id = NULL;
            char *expression = NULL;

            if (!mano_json_fields_read_string(
                    node, MANO_JSON_FIELD("character_id"), &character_id) ||
                !mano_json_fields_read_string(
                    node, MANO_JSON_FIELD("expression"), &expression) ||
                character_id == NULL || expression == NULL) {
                free(character_id);
                free(expression);
                continue;
            }

            int position = 0;

            if (!mano_json_fields_read_numeric_int(
                    node, MANO_JSON_FIELD("position"), &position)) {
                free(character_id);
                free(expression);
                release_actors(&actors);
                return MANO_ERR_PARSE;
            }

            if (position < 0) {
                position = 0;
            } else if (position > 2) {
                position = 2;
            }

            if (mano_list_reserve((void **)&actors.items, &actors.capacity,
                                  actors.count + 1U,
                                  sizeof(mano_script_actor_t)) != MANO_OK) {
                free(character_id);
                free(expression);
                release_actors(&actors);
                return MANO_ERR_ALLOC;
            }

            actors.items[actors.count].character_id = character_id;
            actors.items[actors.count].expression = expression;
            actors.items[actors.count].position = position;
            actors.count += 1U;
        }
    }

    release_actors(out);
    *out = actors;
    return MANO_OK;
}

bool mano_script_json_map_scene_from_json(const mano_json_t *scene_item,
                                          bool *has_map_scene, int *out) {
    if (scene_item == NULL || has_map_scene == NULL || out == NULL) {
        return false;
    }

    int value = 0;

    if (!mano_json_fields_read_numeric_int(
            scene_item, MANO_JSON_FIELD("map_scene"), &value) ||
        value < 0) {
        return false;
    }

    *has_map_scene = true;
    *out = value;
    return true;
}

bool mano_script_json_indoor_echo_from_json(const mano_json_t *scene_item,
                                            bool *out) {
    if (scene_item == NULL || out == NULL) {
        return false;
    }

    return mano_json_fields_read_boolean(scene_item,
                                         MANO_JSON_FIELD("indoor_echo"), out);
}

mano_json_t *mano_script_json_line_to_json(const mano_script_line_t *line) {
    if (line == NULL) {
        return NULL;
    }

    mano_json_t *object = mano_json_create_object();

    if (object == NULL) {
        return NULL;
    }

    const bool ok =
        set_string(object, MANO_JSON_FIELD("text"), line->text) &&
        set_string(object, MANO_JSON_FIELD("speaker"), line->speaker) &&
        set_string(object, MANO_JSON_FIELD("spoken_text"), line->spoken_text) &&
        set_string(object, MANO_JSON_FIELD("voice"), line->voice) &&
        set_bool(object, MANO_JSON_FIELD("voice_ready"), line->voice_ready) &&
        set_number(object, MANO_JSON_FIELD("tone"), (double)line->tone) &&
        set_string(object, MANO_JSON_FIELD("music_id"), line->music_id);

    if (!ok) {
        mano_json_destroy(object);
        return NULL;
    }

    return object;
}

mano_json_t *
mano_script_json_line_actors_to_json(const mano_script_line_t *line) {
    if (line == NULL) {
        return NULL;
    }

    mano_json_t *array = mano_json_create_array();

    if (array == NULL) {
        return NULL;
    }

    for (size_t index = 0U; index < line->actors.count; ++index) {
        const mano_script_actor_t *actor = &line->actors.items[index];
        mano_json_t *object = mano_json_create_object();

        const bool ok = object != NULL &&
                        set_string(object, MANO_JSON_FIELD("character_id"),
                                   actor->character_id) &&
                        set_string(object, MANO_JSON_FIELD("expression"),
                                   actor->expression) &&
                        set_number(object, MANO_JSON_FIELD("position"),
                                   (double)actor->position);

        if (!ok || mano_json_array_push(array, object) != MANO_OK) {
            mano_json_destroy(object);
            mano_json_destroy(array);
            return NULL;
        }
    }

    return array;
}
