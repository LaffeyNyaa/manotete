#include "manotete/game/recording/definition_codec.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/json.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/game/data/character.h"
#include "manotete/game/data/list.h"
#include "manotete/game/data/model_json.h"
#include "manotete/game/data/scene.h"
#include "manotete/game/recording/recording_text.h"

static void music_track_destroy(mano_music_track_t *track) {
    if (track == NULL) {
        return;
    }

    free(track->id);
    free(track->name);
    free(track->rel);
    memset(track, 0, sizeof(*track));
}

bool mano_definition_codec_scene_from_json(const mano_json_t *value,
                                           mano_scene_t *out) {
    if (out == NULL) {
        return false;
    }

    mano_scene_t parsed;
    mano_scene_init(&parsed);

    if (!mano_model_json_scene_from_json(value, &parsed)) {
        mano_scene_destroy(&parsed);
        return false;
    }

    mano_scene_destroy(out);
    *out = parsed;
    return true;
}

bool mano_definition_codec_music_from_json(const mano_json_t *value,
                                           mano_music_track_t *out) {
    if (out == NULL) {
        return false;
    }

    mano_music_track_t parsed = {0};
    parsed.gain = 1.0F;

    if (!mano_model_json_music_from_json(value, &parsed)) {
        music_track_destroy(&parsed);
        return false;
    }

    music_track_destroy(out);
    *out = parsed;
    return true;
}

bool mano_definition_codec_character_from_line(const char *line, size_t size,
                                               mano_character_t *out) {
    if (line == NULL || out == NULL) {
        return false;
    }

    mano_json_t *root = NULL;

    if (mano_json_parse(line, size, &root) != MANO_OK ||
        root->kind != MANO_JSON_OBJECT) {
        mano_json_destroy(root);
        return false;
    }

    mano_character_t parsed;

    bool ok = mano_character_init(&parsed) == MANO_OK &&
              mano_model_json_character_record_from_json(root, &parsed);

    mano_json_destroy(root);

    if (!ok) {
        mano_character_destroy(&parsed);
        return false;
    }

    mano_character_destroy(out);
    *out = parsed;
    return true;
}

mano_json_t *mano_definition_codec_scene_to_json(const mano_scene_t *value) {
    return value == NULL ? NULL : mano_model_json_scene_to_json(value);
}

mano_json_t *
mano_definition_codec_music_to_json(const mano_music_track_t *value) {
    return value == NULL ? NULL : mano_model_json_music_to_json(value);
}

mano_json_t *
mano_definition_codec_character_to_json(const mano_character_t *value) {
    return value == NULL ? NULL : mano_model_json_character_to_json(value);
}

static bool read_scene_items(const mano_json_t *items, mano_scene_list_t *out) {
    mano_scene_list_t result = {0};

    for (const mano_json_t *item = items->child; item != NULL;
         item = item->next) {
        if (mano_list_reserve((void **)&result.items, &result.capacity,
                              result.count + 1U,
                              sizeof(mano_scene_t)) != MANO_OK) {
            for (size_t index = 0; index < result.count; ++index) {
                mano_scene_destroy(&result.items[index]);
            }

            free(result.items);
            return false;
        }

        mano_scene_t *slot = &result.items[result.count];
        mano_scene_init(slot);

        if (!mano_definition_codec_scene_from_json(item, slot)) {
            mano_scene_destroy(slot);

            for (size_t index = 0; index < result.count; ++index) {
                mano_scene_destroy(&result.items[index]);
            }

            free(result.items);
            return false;
        }

        ++result.count;
    }

    for (size_t index = 0; index < out->count; ++index) {
        mano_scene_destroy(&out->items[index]);
    }

    free(out->items);
    *out = result;
    return true;
}

bool mano_definition_codec_read_scenes(const mano_json_t *root, const char *key,
                                       size_t key_size,
                                       mano_scene_list_t *out) {
    if (root == NULL || key == NULL || out == NULL) {
        return false;
    }

    const mano_json_t *items = mano_json_get(root, key, key_size);

    if (items == NULL) {
        return true;
    }

    return items->kind == MANO_JSON_ARRAY && read_scene_items(items, out);
}

static bool read_music_items(const mano_json_t *items,
                             mano_music_track_list_t *out) {
    mano_music_track_list_t result = {0};

    for (const mano_json_t *item = items->child; item != NULL;
         item = item->next) {
        if (mano_list_reserve((void **)&result.items, &result.capacity,
                              result.count + 1U,
                              sizeof(mano_music_track_t)) != MANO_OK) {
            for (size_t index = 0; index < result.count; ++index) {
                music_track_destroy(&result.items[index]);
            }

            free(result.items);
            return false;
        }

        mano_music_track_t *slot = &result.items[result.count];
        memset(slot, 0, sizeof(*slot));
        slot->gain = 1.0F;

        if (!mano_definition_codec_music_from_json(item, slot)) {
            music_track_destroy(slot);

            for (size_t index = 0; index < result.count; ++index) {
                music_track_destroy(&result.items[index]);
            }

            free(result.items);
            return false;
        }

        ++result.count;
    }

    for (size_t index = 0; index < out->count; ++index) {
        music_track_destroy(&out->items[index]);
    }

    free(out->items);
    *out = result;
    return true;
}

bool mano_definition_codec_read_musics(const mano_json_t *root, const char *key,
                                       size_t key_size,
                                       mano_music_track_list_t *out) {
    if (root == NULL || key == NULL || out == NULL) {
        return false;
    }

    const mano_json_t *items = mano_json_get(root, key, key_size);

    if (items == NULL) {
        return true;
    }

    return items->kind == MANO_JSON_ARRAY && read_music_items(items, out);
}
