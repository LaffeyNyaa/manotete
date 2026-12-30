#include "manotete/game/data/model_json.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/json.h"
#include "manotete/engine/core/json_types.h"
#include "manotete/engine/core/status.h"
#include "manotete/game/data/character.h"
#include "manotete/game/data/json_fields.h"
#include "manotete/game/data/list.h"
#include "manotete/game/data/model_types.h"
#include "manotete/game/data/scene.h"
#include "manotete/game/data/text.h"

mano_json_t *mano_model_json_color_to_json(const uint8_t color[3]) {
    if (color == NULL) {
        return NULL;
    }

    mano_json_t *array = mano_json_create_array();

    if (array == NULL) {
        return NULL;
    }

    for (size_t channel = 0U; channel < 3U; ++channel) {
        if (!mano_json_array_push_owned(
                array, mano_json_create_number((double)color[channel]))) {
            mano_json_destroy(array);
            return NULL;
        }
    }

    return array;
}

mano_json_t *mano_model_json_scene_to_json(const mano_scene_t *value) {
    if (value == NULL) {
        return NULL;
    }

    mano_json_t *object = mano_json_create_object();
    mano_json_t *position = mano_json_create_array();

    if (object == NULL || position == NULL) {
        mano_json_destroy(object);
        mano_json_destroy(position);
        return NULL;
    }

    for (size_t axis = 0U; axis < 3U; ++axis) {
        if (!mano_json_array_push_owned(
                position,
                mano_json_create_number((double)value->position[axis]))) {
            mano_json_destroy(position);
            mano_json_destroy(object);
            return NULL;
        }
    }

    bool ok = mano_json_set_string(object, "name", value->name) &&
              mano_json_set_string(object, "image", value->image) &&
              mano_json_set_owned(object, "position", position) &&
              mano_json_set_number(object, "yaw", (double)value->yaw) &&
              mano_json_set_bool(object, "indoor_echo", value->indoor_echo);

    if (ok) {
        position = NULL;
    }

    mano_json_t *adjacent = mano_json_create_array();

    if (ok && adjacent == NULL) {
        ok = false;
    }

    if (ok) {
        for (size_t index = 0U; index < value->adjacent.count; ++index) {
            if (!mano_json_array_push_owned(
                    adjacent, mano_json_create_number(
                                  (double)value->adjacent.items[index]))) {
                ok = false;
                break;
            }
        }
    }

    if (ok) {
        ok = mano_json_set_owned(object, "adjacent", adjacent);

        if (ok) {
            adjacent = NULL;
        }
    }

    mano_json_destroy(adjacent);
    ok = ok && mano_json_set_string(object, "music_id", value->music_id);

    if (!ok) {
        mano_json_destroy(object);
        return NULL;
    }

    return object;
}

bool mano_model_json_scene_from_json(const mano_json_t *value,
                                     mano_scene_t *out) {
    if (value == NULL || out == NULL || value->kind != MANO_JSON_OBJECT) {
        return false;
    }

    if (mano_scene_init(out) != MANO_OK) {
        return false;
    }

    if (!mano_json_fields_read_string(value, "name", sizeof("name") - 1U,
                                      &out->name) ||
        !mano_json_fields_read_string(value, "image", sizeof("image") - 1U,
                                      &out->image) ||
        !mano_json_fields_read_float_array(
            value, "position", sizeof("position") - 1U, out->position) ||
        !mano_json_fields_read_number(value, "yaw", sizeof("yaw") - 1U,
                                      &out->yaw) ||
        !mano_json_fields_read_boolean(value, "indoor_echo",
                                       sizeof("indoor_echo") - 1U,
                                       &out->indoor_echo) ||
        !mano_json_fields_read_int_array(
            value, "adjacent", sizeof("adjacent") - 1U, &out->adjacent) ||
        !mano_json_fields_read_string(
            value, "music_id", sizeof("music_id") - 1U, &out->music_id)) {
        mano_scene_destroy(out);
        return false;
    }

    return true;
}

mano_json_t *mano_model_json_music_to_json(const mano_music_track_t *value) {
    if (value == NULL) {
        return NULL;
    }

    mano_json_t *object = mano_json_create_object();

    if (object == NULL) {
        return NULL;
    }

    const bool ok = mano_json_set_string(object, "id", value->id) &&
                    mano_json_set_string(object, "name", value->name) &&
                    mano_json_set_string(object, "rel", value->rel) &&
                    mano_json_set_number(object, "gain", (double)value->gain) &&
                    mano_json_set_bool(object, "global", value->global);

    if (!ok) {
        mano_json_destroy(object);
        return NULL;
    }

    return object;
}

bool mano_model_json_music_from_json(const mano_json_t *value,
                                     mano_music_track_t *out) {
    if (value == NULL || out == NULL || value->kind != MANO_JSON_OBJECT) {
        return false;
    }

    mano_music_track_t result = {NULL, NULL, NULL, 0.0F, false};

    if (!mano_json_fields_read_string(value, "id", sizeof("id") - 1U,
                                      &result.id) ||
        !mano_json_fields_read_string(value, "name", sizeof("name") - 1U,
                                      &result.name) ||
        !mano_json_fields_read_string(value, "rel", sizeof("rel") - 1U,
                                      &result.rel) ||
        !mano_json_fields_read_number(value, "gain", sizeof("gain") - 1U,
                                      &result.gain) ||
        !mano_json_fields_read_boolean(value, "global", sizeof("global") - 1U,
                                       &result.global)) {
        mano_text_release(&result.id);
        mano_text_release(&result.name);
        mano_text_release(&result.rel);
        return false;
    }

    *out = result;
    return true;
}

mano_json_t *mano_model_json_expression_to_json(const char *name,
                                                size_t name_size,
                                                const char *sprite,
                                                size_t sprite_size,
                                                bool non_humanoid) {
    mano_json_t *object = mano_json_create_object();

    if (object == NULL) {
        return NULL;
    }

    const bool ok =
        mano_json_set_owned(
            object, "name",
            mano_json_create_string(name != NULL ? name : "", name_size)) &&
        mano_json_set_owned(object, "sprite",
                            mano_json_create_string(
                                sprite != NULL ? sprite : "", sprite_size)) &&
        mano_json_set_bool(object, "non_humanoid", non_humanoid);

    if (!ok) {
        mano_json_destroy(object);
        return NULL;
    }

    return object;
}

bool mano_model_json_expression_from_json(const mano_json_t *value,
                                          bool default_non_humanoid,
                                          mano_expression_t *out) {
    if (value == NULL || out == NULL || value->kind != MANO_JSON_OBJECT) {
        return false;
    }

    const mano_json_t *name = mano_json_get(value, "name", sizeof("name") - 1U);

    const mano_json_t *sprite =
        mano_json_get(value, "sprite", sizeof("sprite") - 1U);

    if (name == NULL || name->kind != MANO_JSON_STRING || sprite == NULL ||
        sprite->kind != MANO_JSON_STRING) {
        return false;
    }

    mano_expression_t result = {NULL, NULL, default_non_humanoid};

    if (mano_text_copy(name->text, name->text_size, &result.name) != MANO_OK ||
        mano_text_copy(sprite->text, sprite->text_size, &result.sprite) !=
            MANO_OK ||
        !mano_json_fields_read_boolean(value, "non_humanoid",
                                       sizeof("non_humanoid") - 1U,
                                       &result.non_humanoid)) {
        mano_text_release(&result.name);
        mano_text_release(&result.sprite);
        return false;
    }

    *out = result;
    return true;
}

mano_json_t *mano_model_json_character_to_json(const mano_character_t *value) {
    if (value == NULL) {
        return NULL;
    }

    mano_json_t *object = mano_json_create_object();
    mano_json_t *color = mano_model_json_color_to_json(value->color);
    mano_json_t *expressions = mano_json_create_array();
    mano_json_t *terms = mano_json_create_array();
    mano_json_t *presets = mano_json_create_array();

    if (object == NULL || color == NULL || expressions == NULL ||
        terms == NULL || presets == NULL) {
        mano_json_destroy(object);
        mano_json_destroy(color);
        mano_json_destroy(expressions);
        mano_json_destroy(terms);
        mano_json_destroy(presets);
        return NULL;
    }

    bool ok = mano_json_set_string(object, "id", value->id) &&
              mano_json_set_string(object, "name", value->name) &&
              mano_json_set_owned(object, "color", color) &&
              mano_json_set_number(object, "gender", (double)value->gender) &&
              mano_json_set_number(object, "tts_language",
                                   (double)value->speech_language) &&
              mano_json_set_string(object, "voice", value->voice) &&
              mano_json_set_string(object, "fish_audio_voice",
                                   value->fish_audio_voice) &&
              mano_json_set_string(object, "persona", value->persona);

    if (ok) {
        color = NULL;
    }

    for (size_t index = 0U; ok && index < value->expressions.count; ++index) {
        const mano_expression_t *item = &value->expressions.items[index];

        ok = mano_json_array_push_owned(
            expressions,
            mano_model_json_expression_to_json(
                item->name, item->name != NULL ? strlen(item->name) : 0U,
                item->sprite, item->sprite != NULL ? strlen(item->sprite) : 0U,
                item->non_humanoid));
    }

    for (size_t index = 0U; ok && index < value->terms.count; ++index) {
        const mano_story_term_t *item = &value->terms.items[index];
        mano_json_t *term = mano_json_create_object();

        if (term != NULL &&
            (mano_json_set_string(term, "source", item->source) &&
             mano_json_set_string(term, "target", item->target))) {
            ok = mano_json_array_push_owned(terms, term);

            if (ok) {
                term = NULL;
            }
        } else {
            ok = false;
        }

        mano_json_destroy(term);
    }

    for (size_t index = 0U;
         ok && index < value->presets.count && index < MANO_MAX_PRESETS;
         ++index) {
        const mano_preset_t *item = &value->presets.items[index];
        mano_json_t *preset = mano_json_create_object();

        if (preset != NULL &&
            (mano_json_set_string(preset, "name", item->name) &&
             mano_json_set_string(preset, "text", item->text) &&
             mano_json_set_string(preset, "voice", item->voice))) {
            ok = mano_json_array_push_owned(presets, preset);

            if (ok) {
                preset = NULL;
            }
        } else {
            ok = false;
        }

        mano_json_destroy(preset);
    }

    if (ok) {
        ok = mano_json_set_owned(object, "expressions", expressions) &&
             mano_json_set_owned(object, "terms", terms) &&
             mano_json_set_owned(object, "presets", presets);

        if (ok) {
            expressions = NULL;
            terms = NULL;
            presets = NULL;
        }
    }

    mano_json_destroy(color);
    mano_json_destroy(expressions);
    mano_json_destroy(terms);
    mano_json_destroy(presets);

    if (!ok) {
        mano_json_destroy(object);
        return NULL;
    }

    return object;
}

bool mano_model_json_character_record_from_json(const mano_json_t *root,
                                                mano_character_t *out) {
    if (root == NULL || out == NULL || root->kind != MANO_JSON_OBJECT) {
        return false;
    }

    const mano_json_t *id = mano_json_get(root, "id", sizeof("id") - 1U);
    const mano_json_t *name = mano_json_get(root, "name", sizeof("name") - 1U);

    if (id == NULL || id->kind != MANO_JSON_STRING || name == NULL ||
        name->kind != MANO_JSON_STRING) {
        return false;
    }

    if (mano_character_init(out) != MANO_OK ||
        mano_text_copy(id->text, id->text_size, &out->id) != MANO_OK ||
        mano_text_copy(name->text, name->text_size, &out->name) != MANO_OK) {
        mano_character_destroy(out);
        return false;
    }

    const mano_json_t *color =
        mano_json_get(root, "color", sizeof("color") - 1U);

    if (color != NULL && color->kind == MANO_JSON_ARRAY) {
        size_t channel = 0U;

        for (const mano_json_t *item = color->child;
             item != NULL && channel < 3U; item = item->next, ++channel) {
            out->color[channel] = mano_json_fields_clamped_byte(item);
        }
    }

    if (!mano_json_fields_read_boolean(
            root, "humanoid", sizeof("humanoid") - 1U, &out->humanoid)) {
        mano_character_destroy(out);
        return false;
    }

    const mano_json_t *expressions =
        mano_json_get(root, "expressions", sizeof("expressions") - 1U);

    if (expressions != NULL) {
        if (expressions->kind != MANO_JSON_ARRAY) {
            mano_character_destroy(out);
            return false;
        }

        for (const mano_json_t *item = expressions->child; item != NULL;
             item = item->next) {
            mano_expression_t parsed = {NULL, NULL, false};

            if (!mano_model_json_expression_from_json(item, !out->humanoid,
                                                      &parsed)) {
                mano_character_destroy(out);
                return false;
            }

            if (mano_list_reserve((void **)&out->expressions.items,
                                  &out->expressions.capacity,
                                  out->expressions.count + 1U,
                                  sizeof(mano_expression_t)) != MANO_OK) {
                mano_text_release(&parsed.name);
                mano_text_release(&parsed.sprite);
                mano_character_destroy(out);
                return false;
            }

            out->expressions.items[out->expressions.count] = parsed;
            out->expressions.count += 1U;
        }
    }

    return true;
}
