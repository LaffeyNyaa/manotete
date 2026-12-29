#include "manotete/game/data/storage.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/json.h"
#include "manotete/engine/core/json_types.h"
#include "manotete/engine/core/log.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/engine/platform/file_io_types.h"
#include "manotete/game/data/character.h"
#include "manotete/game/data/entity_paths.h"
#include "manotete/game/data/json_fields.h"
#include "manotete/game/data/list.h"
#include "manotete/game/data/map.h"
#include "manotete/game/data/model_common.h"
#include "manotete/game/data/model_json.h"
#include "manotete/game/data/model_types.h"
#include "manotete/game/data/scene_entry_parser.h"
#include "manotete/game/data/script_parser.h"
#include "manotete/game/data/storage_json.h"
#include "manotete/game/data/store.h"
#include "manotete/game/data/store_types.h"
#include "manotete/game/data/text.h"

#include "locales_embedded.h"

static bool set_child(mano_json_t *object, const char *key,
                      mano_json_t *child) {
    if (child == NULL ||
        mano_json_set(object, key, strlen(key), child) != MANO_OK) {
        mano_json_destroy(child);
        return false;
    }

    return true;
}

static bool set_string(mano_json_t *object, const char *key, const char *text) {
    return set_child(object, key,
                     mano_json_create_string(text != NULL ? text : "",
                                             text != NULL ? strlen(text) : 0U));
}

static bool set_number(mano_json_t *object, const char *key, double value) {
    return set_child(object, key, mano_json_create_number(value));
}

static bool push_child(mano_json_t *array, mano_json_t *child) {
    if (child == NULL || mano_json_array_push(array, child) != MANO_OK) {
        mano_json_destroy(child);
        return false;
    }

    return true;
}

mano_status_t mano_storage_json_read_document(const char *directory,
                                              size_t directory_size,
                                              const char *file_name,
                                              size_t file_name_size,
                                              mano_json_t **out) {
    if (out == NULL) {
        return MANO_ERR_INVALID;
    }

    const mano_text_result_t path =
        mano_file_join(directory, directory_size, file_name, file_name_size);

    if (path.status != MANO_OK) {
        return path.status;
    }

    bool exists = false;

    const mano_status_t status =
        mano_file_io_exists(path.text, strlen(path.text), &exists);

    if (status != MANO_OK) {
        free(path.text);
        return status;
    }

    if (!exists) {
        free(path.text);
        return MANO_ERR_NOT_FOUND;
    }

    const mano_text_result_t text =
        mano_file_io_read_text(path.text, strlen(path.text));

    free(path.text);

    if (text.status != MANO_OK) {
        // An unreadable document reads as absent, so its reason reaches the log
        // or a damaged entity file is invisible.
        mano_log_message_args(MANO_LOG_LEVEL_WARNING,
                              mano_i18n_embedded_key_logUnexpectedError,
                              "document read failed");

        return MANO_ERR_NOT_FOUND;
    }

    const mano_status_t parsed =
        mano_json_parse(text.text, strlen(text.text), out);

    free(text.text);

    if (parsed != MANO_OK) {
        mano_log_message_args(MANO_LOG_LEVEL_WARNING,
                              mano_i18n_embedded_key_logUnexpectedError,
                              "document parse failed");

        return MANO_ERR_NOT_FOUND;
    }

    return MANO_OK;
}

static mano_status_t reset_character(const char *id, size_t id_size,
                                     mano_character_t *out) {
    if (mano_character_init(out) != MANO_OK ||
        mano_text_copy(id, id_size, &out->id) != MANO_OK) {
        return MANO_ERR_ALLOC;
    }

    const mano_locale_t *locale = mano_locale_instance();

    const char *label =
        locale != NULL
            ? mano_locale_tr(locale, mano_i18n_embedded_key_characterNew,
                             strlen(mano_i18n_embedded_key_characterNew))
            : NULL;

    if (mano_text_copy(label, label != NULL ? strlen(label) : 0U, &out->name) !=
        MANO_OK) {
        mano_character_destroy(out);
        return MANO_ERR_ALLOC;
    }

    out->color[0] = 140U;
    out->color[1] = 160U;
    out->color[2] = 255U;
    out->gender = MANO_GENDER_OTHER;
    out->speech_language = MANO_TTS_LANGUAGE_ORIGINAL;
    return MANO_OK;
}

static mano_status_t reset_map(const char *id, size_t id_size,
                               mano_map_t *out) {
    if (mano_map_init(out) != MANO_OK ||
        mano_text_copy(id, id_size, &out->id) != MANO_OK) {
        return MANO_ERR_ALLOC;
    }

    const mano_locale_t *locale = mano_locale_instance();

    const char *label =
        locale != NULL ? mano_locale_tr(locale, mano_i18n_embedded_key_mapNew,
                                        strlen(mano_i18n_embedded_key_mapNew))
                       : NULL;

    if (mano_text_copy(label, label != NULL ? strlen(label) : 0U, &out->name) !=
        MANO_OK) {
        mano_map_destroy(out);
        return MANO_ERR_ALLOC;
    }

    return MANO_OK;
}

static void parse_color(const mano_json_t *root, mano_character_t *out) {
    const mano_json_t *color =
        mano_json_get(root, "color", sizeof("color") - 1U);

    if (color == NULL || color->kind != MANO_JSON_ARRAY) {
        return;
    }

    size_t channel = 0U;

    for (const mano_json_t *item = color->child; item != NULL && channel < 3U;
         item = item->next, ++channel) {
        if (item->kind == MANO_JSON_NUMBER) {
            out->color[channel] = mano_json_fields_clamped_byte(item);
        }
    }
}

static bool parse_expressions(const mano_json_t *root, mano_character_t *out) {
    const mano_json_t *items =
        mano_json_get(root, "expressions", sizeof("expressions") - 1U);

    bool legacy = false;

    if (items == NULL || items->kind != MANO_JSON_ARRAY) {
        return false;
    }

    for (const mano_json_t *item = items->child; item != NULL;
         item = item->next) {
        if (item->kind != MANO_JSON_OBJECT) {
            continue;
        }

        const mano_json_t *name =
            mano_json_get(item, "name", sizeof("name") - 1U);

        const mano_json_t *sprite =
            mano_json_get(item, "sprite", sizeof("sprite") - 1U);

        if (name == NULL || name->kind != MANO_JSON_STRING || sprite == NULL ||
            sprite->kind != MANO_JSON_STRING) {
            continue;
        }

        const int index = (int)out->expressions.count;

        mano_expression_t *added = mano_character_expression_add(
            out, name->text, name->text_size, sprite->text, sprite->text_size);

        if (added == NULL) {
            continue;
        }

        const mano_json_t *flag =
            mano_json_get(item, "non_humanoid", sizeof("non_humanoid") - 1U);

        if (flag != NULL && flag->kind == MANO_JSON_BOOL) {
            added->non_humanoid = flag->value.boolean;
        } else {
            added->non_humanoid = !out->humanoid;
            legacy = true;
        }

        (void)index;
    }

    return legacy;
}

static void parse_terms(const mano_json_t *root, mano_character_t *out) {
    const mano_json_t *items =
        mano_json_get(root, "terms", sizeof("terms") - 1U);

    if (items == NULL || items->kind != MANO_JSON_ARRAY) {
        return;
    }

    for (const mano_json_t *item = items->child; item != NULL;
         item = item->next) {
        if (item->kind != MANO_JSON_OBJECT) {
            continue;
        }

        const mano_json_t *source =
            mano_json_get(item, "source", sizeof("source") - 1U);

        const mano_json_t *target =
            mano_json_get(item, "target", sizeof("target") - 1U);

        if (source == NULL || source->kind != MANO_JSON_STRING ||
            target == NULL || target->kind != MANO_JSON_STRING) {
            continue;
        }

        mano_story_term_t *term_data = mano_character_term_add(out);

        if (term_data == NULL) {
            break;
        }

        (void)mano_text_copy(source->text, source->text_size,
                             &term_data->source);

        (void)mano_text_copy(target->text, target->text_size,
                             &term_data->target);
    }
}

static void parse_presets(const mano_json_t *root, mano_character_t *out) {
    const mano_json_t *items =
        mano_json_get(root, "presets", sizeof("presets") - 1U);

    if (items == NULL || items->kind != MANO_JSON_ARRAY) {
        return;
    }

    for (const mano_json_t *item = items->child; item != NULL;
         item = item->next) {
        if (item->kind != MANO_JSON_OBJECT) {
            continue;
        }

        const mano_json_t *preset_name =
            mano_json_get(item, "name", sizeof("name") - 1U);

        const mano_json_t *text =
            mano_json_get(item, "text", sizeof("text") - 1U);

        if (preset_name == NULL || preset_name->kind != MANO_JSON_STRING ||
            text == NULL || text->kind != MANO_JSON_STRING) {
            continue;
        }

        const mano_text_result_t name =
            mano_name_trim(preset_name->text, preset_name->text_size);

        const mano_text_result_t speech =
            mano_name_trim(text->text, text->text_size);

        if (name.status != MANO_OK || speech.status != MANO_OK ||
            name.text[0] == '\0' ||
            strlen(name.text) > MANO_PRESET_NAME_CAPACITY ||
            speech.text[0] == '\0' ||
            text->text_size > MANO_PRESET_TEXT_CAPACITY) {
            free(name.text);
            free(speech.text);
            continue;
        }

        free(speech.text);
        mano_preset_t *preset_data = mano_character_preset_add(out);

        if (preset_data == NULL) {
            free(name.text);
            break;
        }

        (void)mano_text_assign(&preset_data->name, name.text,
                               strlen(name.text));

        (void)mano_text_assign(&preset_data->text, text->text, text->text_size);

        (void)mano_json_fields_read_string(item, "voice", sizeof("voice") - 1U,
                                           &preset_data->voice);

        free(name.text);
    }
}

static bool parse_character_fields(const mano_json_t *root, const char *id,
                                   size_t id_size, mano_character_t *out,
                                   bool *changed) {
    if (root == NULL || root->kind != MANO_JSON_OBJECT ||
        reset_character(id, id_size, out) != MANO_OK) {
        return false;
    }

    bool repaired = false;

    const bool legacy_humanoid =
        mano_json_has(root, "humanoid", sizeof("humanoid") - 1U);

    char *stored_id = NULL;

    (void)mano_json_fields_read_string(root, "id", sizeof("id") - 1U,
                                       &stored_id);

    (void)mano_json_fields_read_string(root, "name", sizeof("name") - 1U,
                                       &out->name);

    parse_color(root, out);

    const mano_json_t *gender =
        mano_json_get(root, "gender", sizeof("gender") - 1U);

    if (gender != NULL && gender->kind == MANO_JSON_NUMBER) {
        const int value = mano_json_fields_clamped_int(gender);

        if (value >= 0 && value <= (int)MANO_GENDER_OTHER) {
            out->gender = (mano_gender_kind_t)value;
        }
    }

    (void)mano_json_fields_read_boolean(
        root, "humanoid", sizeof("humanoid") - 1U, &out->humanoid);

    const mano_json_t *language =
        mano_json_get(root, "tts_language", sizeof("tts_language") - 1U);

    if (language != NULL && language->kind == MANO_JSON_NUMBER) {
        const int value = mano_json_fields_clamped_int(language);

        if (value >= 0 && value < (int)MANO_TTS_LANGUAGE_COUNT) {
            out->speech_language = (mano_tts_language_t)value;
        }
    }

    (void)mano_json_fields_read_string(root, "voice", sizeof("voice") - 1U,
                                       &out->voice);

    (void)mano_json_fields_read_string(root, "fish_audio_voice",
                                       sizeof("fish_audio_voice") - 1U,
                                       &out->fish_audio_voice);

    (void)mano_json_fields_read_string(root, "persona", sizeof("persona") - 1U,
                                       &out->persona);

    const bool legacy_expressions = parse_expressions(root, out);
    parse_terms(root, out);
    parse_presets(root, out);

    if (stored_id != NULL && strcmp(stored_id, id) != 0) {
        const mano_id_pair_t rename = {stored_id, (char *)id};
        mano_entity_paths_rewrite_character_paths(out, &rename);
        repaired = true;
    }

    free(stored_id);

    if (legacy_humanoid || legacy_expressions) {
        repaired = true;
    }

    if (changed != NULL) {
        *changed = repaired;
    }

    return true;
}

static void parse_musics(const mano_json_t *root, mano_map_t *out) {
    const mano_json_t *items =
        mano_json_get(root, "musics", sizeof("musics") - 1U);

    if (items == NULL || items->kind != MANO_JSON_ARRAY) {
        return;
    }

    for (const mano_json_t *item = items->child; item != NULL;
         item = item->next) {
        if (item->kind != MANO_JSON_OBJECT) {
            continue;
        }

        const mano_json_t *track_id =
            mano_json_get(item, "id", sizeof("id") - 1U);

        const mano_json_t *rel = mano_json_get(item, "rel", sizeof("rel") - 1U);

        if (track_id == NULL || track_id->kind != MANO_JSON_STRING ||
            track_id->text_size == 0U || rel == NULL ||
            rel->kind != MANO_JSON_STRING || rel->text_size == 0U) {
            continue;
        }

        mano_music_track_t music = {NULL, NULL, NULL, 0.0F, false};

        if (mano_text_copy(track_id->text, track_id->text_size, &music.id) !=
                MANO_OK ||
            mano_text_copy(rel->text, rel->text_size, &music.rel) != MANO_OK ||
            !mano_json_fields_read_string(item, "name", sizeof("name") - 1U,
                                          &music.name)) {
            mano_text_release(&music.id);
            mano_text_release(&music.rel);
            continue;
        }

        const mano_json_t *gain =
            mano_json_get(item, "gain", sizeof("gain") - 1U);

        if (gain != NULL && gain->kind == MANO_JSON_NUMBER) {
            const double value = gain->value.number;

            music.gain = (float)(value < 0.0    ? 0.0
                                 : value > 16.0 ? 16.0
                                                : value);
        }

        (void)mano_json_fields_read_boolean(
            item, "global", sizeof("global") - 1U, &music.global);

        if (mano_map_music_add(out, &music) < 0) {
            mano_text_release(&music.id);
            mano_text_release(&music.name);
            mano_text_release(&music.rel);
        }
    }
}

static bool parse_map_fields(const mano_json_t *root, const char *id,
                             size_t id_size, mano_map_t *out, bool *changed) {
    if (root == NULL || root->kind != MANO_JSON_OBJECT ||
        reset_map(id, id_size, out) != MANO_OK) {
        return false;
    }

    bool repaired = false;
    char *stored_id = NULL;

    (void)mano_json_fields_read_string(root, "id", sizeof("id") - 1U,
                                       &stored_id);

    (void)mano_json_fields_read_string(root, "name", sizeof("name") - 1U,
                                       &out->name);

    (void)mano_json_fields_read_string(
        root, "thumbnail", sizeof("thumbnail") - 1U, &out->thumbnail);

    (void)mano_json_fields_read_string(
        root, "background", sizeof("background") - 1U, &out->background);

    int stored_spawn = MANO_NO_SPAWN_SCENE_VALUE;

    (void)mano_json_fields_read_int(root, "spawn_scene",
                                    sizeof("spawn_scene") - 1U, &stored_spawn);

    if (stored_spawn >= 0) {
        out->has_spawn_scene = true;
        out->spawn_scene = stored_spawn;
    }

    mano_scene_adjacency_edge_list_t edges = {NULL, 0U, 0U};

    const mano_json_t *scenes =
        mano_json_get(root, "scenes", sizeof("scenes") - 1U);

    if (scenes != NULL && scenes->kind == MANO_JSON_ARRAY) {
        for (const mano_json_t *item = scenes->child; item != NULL;
             item = item->next) {
            if (item->kind == MANO_JSON_OBJECT) {
                mano_scene_entry_parser_parse(item, out, &edges);
            }
        }
    }

    for (size_t index = 0U; index < edges.count; ++index) {
        if (edges.items[index].other_index >= 0) {
            mano_map_scene_add_adjacent(out, edges.items[index].scene_index,
                                        (size_t)edges.items[index].other_index);
        }
    }

    free(edges.items);
    parse_musics(root, out);

    if (!out->has_spawn_scene && out->scenes.count != 0U) {
        out->has_spawn_scene = true;
        out->spawn_scene = 0;
    }

    if (out->has_spawn_scene &&
        (out->spawn_scene < 0 ||
         (size_t)out->spawn_scene >= out->scenes.count)) {
        if (out->scenes.count == 0U) {
            out->has_spawn_scene = false;
            out->spawn_scene = 0;
        } else {
            out->spawn_scene = (int)out->scenes.count - 1;
        }
    }

    if (stored_id != NULL && strcmp(stored_id, id) != 0) {
        const mano_id_pair_t rename = {stored_id, (char *)id};
        mano_entity_paths_rewrite_map_paths(out, &rename);
        repaired = true;
    }

    free(stored_id);

    if (changed != NULL) {
        *changed = repaired;
    }

    return true;
}

mano_status_t mano_storage_json_parse_character(const char *directory,
                                                size_t directory_size,
                                                const char *id, size_t id_size,
                                                mano_character_t *out,
                                                bool *changed) {
    mano_json_t *document = NULL;

    const mano_status_t status = mano_storage_json_read_document(
        directory, directory_size, "character.json",
        sizeof("character.json") - 1U, &document);

    if (status != MANO_OK) {
        return status;
    }

    const bool ok = parse_character_fields(document, id, id_size, out, changed);
    mano_json_destroy(document);
    return ok ? MANO_OK : MANO_ERR_INVALID;
}

mano_status_t mano_storage_json_parse_map(const char *directory,
                                          size_t directory_size, const char *id,
                                          size_t id_size, mano_map_t *out,
                                          bool *changed) {
    mano_json_t *document = NULL;

    const mano_status_t status =
        mano_storage_json_read_document(directory, directory_size, "map.json",
                                        sizeof("map.json") - 1U, &document);

    if (status != MANO_OK) {
        return status;
    }

    const bool ok = parse_map_fields(document, id, id_size, out, changed);
    mano_json_destroy(document);
    return ok ? MANO_OK : MANO_ERR_INVALID;
}

mano_status_t mano_storage_json_character_from_json(const mano_json_t *root,
                                                    const char *id,
                                                    size_t id_size,
                                                    mano_character_t *out) {
    return parse_character_fields(root, id, id_size, out, NULL)
               ? MANO_OK
               : MANO_ERR_INVALID;
}

mano_status_t mano_storage_json_map_from_json(const mano_json_t *root,
                                              const char *id, size_t id_size,
                                              mano_map_t *out) {
    return parse_map_fields(root, id, id_size, out, NULL) ? MANO_OK
                                                          : MANO_ERR_INVALID;
}

mano_json_t *
mano_storage_json_map_document_to_json(const mano_map_t *map_data) {
    if (map_data == NULL) {
        return NULL;
    }

    mano_json_t *object = mano_json_create_object();
    mano_json_t *scenes = mano_json_create_array();
    mano_json_t *musics = mano_json_create_array();

    if (object == NULL || scenes == NULL || musics == NULL) {
        mano_json_destroy(object);
        mano_json_destroy(scenes);
        mano_json_destroy(musics);
        return NULL;
    }

    bool ok = set_string(object, "id", map_data->id) &&
              set_string(object, "name", map_data->name) &&
              set_string(object, "thumbnail", map_data->thumbnail) &&
              set_string(object, "background", map_data->background) &&
              set_number(object, "spawn_scene",
                         (double)(map_data->has_spawn_scene
                                      ? map_data->spawn_scene
                                      : MANO_NO_SPAWN_SCENE_VALUE));

    for (size_t index = 0U; ok && index < map_data->scenes.count; ++index) {
        ok = push_child(scenes, mano_model_json_scene_to_json(
                                    &map_data->scenes.items[index]));
    }

    for (size_t index = 0U; ok && index < map_data->musics.count; ++index) {
        ok = push_child(musics, mano_model_json_music_to_json(
                                    &map_data->musics.items[index]));
    }

    if (ok) {
        ok = set_child(object, "scenes", scenes) &&
             set_child(object, "musics", musics);

        if (ok) {
            scenes = NULL;
            musics = NULL;
        }
    }

    mano_json_destroy(scenes);
    mano_json_destroy(musics);

    if (!ok) {
        mano_json_destroy(object);
        return NULL;
    }

    return object;
}

typedef enum mano_load_kind {
    MANO_LOAD_CHARACTERS = 0,
    MANO_LOAD_MAPS,
} mano_load_kind_t;

typedef struct mano_load_context {
    mano_store_t *data;
    const char *directory;
    size_t directory_size;
    mano_load_kind_t kind;
} mano_load_context_t;

static bool visit_library_entry(const char *name, size_t name_size,
                                bool is_directory, void *user) {
    if (!is_directory) {
        return true;
    }

    const mano_load_context_t *context = user;

    const mano_text_result_t path = mano_file_join(
        context->directory, context->directory_size, name, name_size);

    if (path.status != MANO_OK) {
        return true;
    }

    if (context->kind == MANO_LOAD_CHARACTERS) {
        mano_character_t parsed = {0};
        bool repaired = false;

        if (mano_storage_json_parse_character(path.text, strlen(path.text),
                                              name, name_size, &parsed,
                                              &repaired) == MANO_OK) {
            if (repaired) {
                (void)mano_store_character_save(context->data, &parsed);
            }

            mano_character_list_t *items =
                mano_store_characters_mut(context->data);

            if (items != NULL &&
                mano_list_reserve((void **)&items->items, &items->capacity,
                                  items->count + 1U,
                                  sizeof(mano_character_t)) == MANO_OK) {
                items->items[items->count] = parsed;
                items->count += 1U;
            } else {
                mano_character_destroy(&parsed);
            }
        }
    } else {
        mano_map_t parsed = {0};
        bool repaired = false;

        if (mano_storage_json_parse_map(path.text, strlen(path.text), name,
                                        name_size, &parsed,
                                        &repaired) == MANO_OK) {
            if (repaired) {
                (void)mano_store_map_save(context->data, &parsed);
            }

            mano_map_list_t *items = mano_store_maps_mut(context->data);

            if (items != NULL &&
                mano_list_reserve((void **)&items->items, &items->capacity,
                                  items->count + 1U,
                                  sizeof(mano_map_t)) == MANO_OK) {
                items->items[items->count] = parsed;
                items->count += 1U;
            } else {
                mano_map_destroy(&parsed);
            }
        }
    }

    free(path.text);
    return true;
}

static void load_library(mano_store_t *data, const char *folder,
                         size_t folder_size, mano_load_kind_t kind) {
    if (data == NULL) {
        return;
    }

    const char *user_dir = mano_store_user_dir(data);

    const mano_text_result_t directory =
        mano_file_join(user_dir, strlen(user_dir), folder, folder_size);

    if (directory.status != MANO_OK) {
        return;
    }

    mano_load_context_t context = {data, directory.text, strlen(directory.text),
                                   kind};

    (void)mano_file_io_entries(directory.text, strlen(directory.text), "", 0U,
                               MANO_FILE_ENTRY_FILTER_DIRECTORIES,
                               visit_library_entry, &context);

    free(directory.text);
}

void mano_storage_io_load_characters(mano_store_t *data) {
    load_library(data, "characters", sizeof("characters") - 1U,
                 MANO_LOAD_CHARACTERS);
}

void mano_storage_io_load_maps(mano_store_t *data) {
    load_library(data, "maps", sizeof("maps") - 1U, MANO_LOAD_MAPS);
}
