#include "manotete/game/recording/definition.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/json.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/game/data/character.h"
#include "manotete/game/data/json_fields.h"
#include "manotete/game/data/list.h"
#include "manotete/game/data/model_json.h"
#include "manotete/game/data/scene.h"
#include "manotete/game/recording/definition_codec.h"
#include "manotete/game/recording/package_json_io.h"
#include "manotete/game/recording/paths.h"
#include "manotete/game/recording/recording_io.h"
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

mano_text_result_t mano_definition_asset_path(const char *directory,
                                              size_t directory_size,
                                              const char *rel,
                                              size_t rel_size) {
    mano_text_result_t assets =
        mano_file_join(directory, directory_size, MANO_RECORDING_ASSETS_NAME,
                       sizeof(MANO_RECORDING_ASSETS_NAME) - 1U);

    if (assets.status != MANO_OK) {
        return assets;
    }

    mano_text_result_t path =
        mano_file_join(assets.text, strlen(assets.text), rel, rel_size);

    free(assets.text);
    return path;
}

mano_text_result_t mano_definition_voice_path(const char *directory,
                                              size_t directory_size,
                                              const char *rel,
                                              size_t rel_size) {
    mano_text_result_t voices =
        mano_file_join(directory, directory_size, MANO_RECORDING_VOICES_NAME,
                       sizeof(MANO_RECORDING_VOICES_NAME) - 1U);

    if (voices.status != MANO_OK) {
        return voices;
    }

    mano_text_result_t path =
        mano_file_join(voices.text, strlen(voices.text), rel, rel_size);

    free(voices.text);
    return path;
}

void mano_recording_map_definition_init(mano_recording_map_definition_t *out) {
    memset(out, 0, sizeof(*out));
}

void mano_recording_map_definition_destroy(
    mano_recording_map_definition_t *value) {
    if (value == NULL) {
        return;
    }

    for (size_t index = 0; index < value->scenes.count; ++index) {
        mano_scene_destroy(&value->scenes.items[index]);
    }

    free(value->scenes.items);

    for (size_t index = 0; index < value->musics.count; ++index) {
        music_track_destroy(&value->musics.items[index]);
    }

    free(value->musics.items);
    free(value->id);
    free(value->name);
    free(value->thumbnail);
    memset(value, 0, sizeof(*value));
}

void mano_character_definition_list_destroy(
    mano_character_definition_list_t *list) {
    if (list == NULL) {
        return;
    }

    for (size_t index = 0; index < list->count; ++index) {
        mano_character_destroy(&list->items[index]);
    }

    free(list->items);
    list->items = NULL;
    list->count = 0U;
    list->capacity = 0U;
}

bool mano_definition_read_map(const char *directory, size_t directory_size,
                              mano_recording_map_definition_t *out,
                              char **error) {
    if (out == NULL) {
        return false;
    }

    mano_recording_map_definition_destroy(out);
    mano_recording_map_definition_init(out);

    mano_package_json_io_t *io = mano_package_json_io_create();
    mano_json_t *root = NULL;

    bool ok = io != NULL &&
              mano_package_json_io_read_json(
                  io, directory, directory_size, MANO_RECORDING_MAP_NAME,
                  sizeof(MANO_RECORDING_MAP_NAME) - 1U, &root, error);

    int spawn = MANO_DEFINITION_NO_SPAWN_SCENE_JSON;

    if (ok) {
        ok = mano_json_fields_read_string(root, "id", sizeof("id") - 1U,
                                          &out->id) &&
             mano_json_fields_read_string(root, "name", sizeof("name") - 1U,
                                          &out->name) &&
             mano_json_fields_read_string(root, "thumbnail",
                                          sizeof("thumbnail") - 1U,
                                          &out->thumbnail) &&
             mano_json_fields_read_int(root, "spawn_scene",
                                       sizeof("spawn_scene") - 1U, &spawn) &&
             mano_definition_codec_read_scenes(
                 root, "scenes", sizeof("scenes") - 1U, &out->scenes) &&
             mano_definition_codec_read_musics(
                 root, "musics", sizeof("musics") - 1U, &out->musics);
    }

    if (ok) {
        out->has_spawn_scene = spawn >= 0;
        out->spawn_scene = out->has_spawn_scene ? spawn : 0;
    }

    mano_json_destroy(root);
    mano_package_json_io_destroy(io);

    if (!ok) {
        mano_recording_map_definition_destroy(out);

        return mano_recording_io_fail(error, "packageErrorFormat",
                                      sizeof("packageErrorFormat") - 1U);
    }

    return true;
}

static bool set_text(mano_json_t *root, const char *key, const char *text) {
    const char *value = text != NULL ? text : "";
    mano_json_t *node = mano_json_create_string(value, strlen(value));

    if (node == NULL) {
        return false;
    }

    return mano_json_set(root, key, strlen(key), node) == MANO_OK;
}

static bool append_array(mano_json_t *root, const char *key,
                         mano_json_t *array) {
    if (array == NULL) {
        return false;
    }

    return mano_json_set(root, key, strlen(key), array) == MANO_OK;
}

bool mano_definition_write_map(const char *directory, size_t directory_size,
                               const mano_recording_map_definition_t *value,
                               char **error) {
    if (value == NULL) {
        return false;
    }

    mano_json_t *root = mano_json_create_object();
    mano_json_t *scenes = mano_json_create_array();
    mano_json_t *musics = mano_json_create_array();

    int spawn = value->has_spawn_scene ? value->spawn_scene
                                       : MANO_DEFINITION_NO_SPAWN_SCENE_JSON;

    mano_json_t *spawn_node = mano_json_create_number((double)spawn);

    bool ok = root != NULL && scenes != NULL && musics != NULL &&
              spawn_node != NULL && set_text(root, "id", value->id) &&
              set_text(root, "name", value->name) &&
              set_text(root, "thumbnail", value->thumbnail) &&
              mano_json_set(root, "spawn_scene", sizeof("spawn_scene") - 1U,
                            spawn_node) == MANO_OK;

    if (ok) {
        spawn_node = NULL;
    }

    for (size_t index = 0; ok && index < value->scenes.count; ++index) {
        mano_json_t *node =
            mano_definition_codec_scene_to_json(&value->scenes.items[index]);

        ok = node != NULL && mano_json_array_push(scenes, node) == MANO_OK;

        if (!ok) {
            mano_json_destroy(node);
        }
    }

    for (size_t index = 0; ok && index < value->musics.count; ++index) {
        mano_json_t *node =
            mano_definition_codec_music_to_json(&value->musics.items[index]);

        ok = node != NULL && mano_json_array_push(musics, node) == MANO_OK;

        if (!ok) {
            mano_json_destroy(node);
        }
    }

    if (ok) {
        ok = append_array(root, "scenes", scenes) &&
             append_array(root, "musics", musics);

        if (ok) {
            scenes = NULL;
            musics = NULL;
        }
    }

    if (ok) {
        mano_package_json_io_t *io = mano_package_json_io_create();

        ok = io != NULL &&
             mano_package_json_io_write_json(
                 io, directory, directory_size, MANO_RECORDING_MAP_NAME,
                 sizeof(MANO_RECORDING_MAP_NAME) - 1U, root, error);

        mano_package_json_io_destroy(io);
    }

    mano_json_destroy(spawn_node);
    mano_json_destroy(scenes);
    mano_json_destroy(musics);
    mano_json_destroy(root);

    if (!ok) {
        return mano_recording_io_fail(error, "packageErrorSave",
                                      sizeof("packageErrorSave") - 1U);
    }

    return true;
}

bool mano_definition_append_character(
    const char *directory, size_t directory_size,
    const mano_recording_character_definition_t *value, char **error) {
    if (value == NULL) {
        return false;
    }

    mano_package_json_io_t *io = mano_package_json_io_create();

    bool ok = io != NULL && mano_package_json_io_ensure_directory(
                                io, directory, directory_size, error);

    mano_json_t *root = NULL;
    const mano_json_t *expressions = NULL;

    if (ok) {
        root = mano_definition_codec_character_to_json(value);

        expressions =
            mano_json_get(root, "expressions", sizeof("expressions") - 1U);

        ok = root != NULL && expressions != NULL &&
             expressions->kind == MANO_JSON_ARRAY;
    }

    if (ok) {
        mano_text_result_t dumped = mano_json_dump(root);
        ok = dumped.status == MANO_OK;

        if (ok) {
            size_t length = strlen(dumped.text);
            char *line = malloc(length + 2U);

            if (line == NULL) {
                ok = false;
            } else {
                memcpy(line, dumped.text, length);
                line[length] = '\n';
                line[length + 1U] = '\0';

                mano_text_result_t path = mano_file_join(
                    directory, directory_size, MANO_RECORDING_CHARACTERS_NAME,
                    sizeof(MANO_RECORDING_CHARACTERS_NAME) - 1U);

                ok = path.status == MANO_OK &&
                     mano_recording_io_append_line(path.text, strlen(path.text),
                                                   line, length + 1U);

                free(path.text);
                free(line);
            }
        }

        free(dumped.text);
    }

    mano_json_destroy(root);
    mano_package_json_io_destroy(io);

    if (!ok) {
        return mano_recording_io_fail(error, "packageErrorSave",
                                      sizeof("packageErrorSave") - 1U);
    }

    return true;
}

bool mano_definition_read_characters(const char *directory,
                                     size_t directory_size,
                                     mano_character_definition_list_t *out,
                                     char **error) {
    if (out == NULL) {
        return false;
    }

    mano_character_definition_list_destroy(out);

    mano_text_result_t path = mano_file_join(
        directory, directory_size, MANO_RECORDING_CHARACTERS_NAME,
        sizeof(MANO_RECORDING_CHARACTERS_NAME) - 1U);

    if (path.status != MANO_OK) {
        return false;
    }

    bool exists = false;

    bool ok =
        mano_file_io_exists(path.text, strlen(path.text), &exists) == MANO_OK &&
        !exists;

    if (ok) {
        mano_recording_text_list_t lines = {0};

        ok = mano_recording_io_read_lines(path.text, strlen(path.text), &lines);

        if (ok) {
            size_t final_line = mano_recording_io_last_content_line(&lines);
            mano_character_definition_list_t result = {0};

            for (size_t index = 0; ok && index < lines.count; ++index) {
                if (lines.items[index][0] == '\0') {
                    continue;
                }

                if (mano_list_reserve(
                        (void **)&result.items, &result.capacity,
                        result.count + 1U,
                        sizeof(mano_recording_character_definition_t)) !=
                    MANO_OK) {
                    ok = false;
                    break;
                }

                mano_recording_character_definition_t *slot =
                    &result.items[result.count];

                if (mano_character_init(slot) != MANO_OK) {
                    ok = false;
                    break;
                }

                const char *line = lines.items[index];

                if (!mano_definition_codec_character_from_line(
                        line, strlen(line), slot)) {
                    mano_character_destroy(slot);

                    if (index == final_line) {
                        break;
                    }

                    ok = false;
                    break;
                }

                ++result.count;
            }

            if (ok) {
                *out = result;
            } else {
                mano_character_definition_list_destroy(&result);
            }
        }

        mano_recording_text_list_destroy(&lines);
    }

    free(path.text);

    if (!ok) {
        return mano_recording_io_fail(error, "packageErrorFormat",
                                      sizeof("packageErrorFormat") - 1U);
    }

    return true;
}
