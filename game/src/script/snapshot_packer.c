#include "manotete/game/script/snapshot_packer.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/json.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/platform/archive.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/game/data/list.h"
#include "manotete/game/data/model_json.h"
#include "manotete/game/data/script.h"
#include "manotete/game/data/text.h"
#include "manotete/game/net/protocol_core.h"
#include "manotete/game/script/package_parts.h"
#include "manotete/game/script/room_snapshot.h"
#include "manotete/game/script/snapshot_packer_types.h"

void mano_character_ref_list_destroy(mano_character_ref_list_t *list) {
    if (list == NULL) {
        return;
    }

    free(list->items);
    list->items = NULL;
    list->count = 0U;
    list->capacity = 0U;
}

void mano_snapshot_writer_init(mano_snapshot_writer_t *writer) {
    if (writer == NULL) {
        return;
    }

    writer->entries = mano_archive_entry_list_create();
    writer->names = (mano_string_list_t){NULL, 0U, 0U};
    writer->total = 0U;
    writer->result = (mano_room_snapshot_result_t){MANO_ROOM_SNAPSHOT_OK, NULL};
}

void mano_snapshot_writer_destroy(mano_snapshot_writer_t *writer) {
    if (writer == NULL) {
        return;
    }

    mano_archive_entry_list_destroy(writer->entries);
    mano_string_list_destroy(&writer->names);
    mano_room_snapshot_result_destroy(&writer->result);
    writer->entries = NULL;
    writer->total = 0U;
}

static bool mano_snapshot_index_has(const mano_string_list_t *index,
                                    const char *rel, size_t rel_size) {
    for (size_t i = 0; i < index->count; ++i) {
        if (strlen(index->items[i]) == rel_size &&
            memcmp(index->items[i], rel, rel_size) == 0) {
            return true;
        }
    }

    return false;
}

static bool mano_snapshot_index_push(mano_string_list_t *index, const char *rel,
                                     size_t rel_size) {
    if (mano_list_reserve((void **)&index->items, &index->capacity,
                          index->count + 1U, sizeof(char *)) != MANO_OK) {
        return false;
    }

    char *copy = NULL;

    if (mano_text_copy(rel, rel_size, &copy) != MANO_OK) {
        return false;
    }

    index->items[index->count++] = copy;

    return true;
}

static void mano_snapshot_plan_file(mano_room_snapshot_file_list_t *files,
                                    const mano_string_list_t *index,
                                    const char *rel, size_t rel_size,
                                    bool required) {
    if (rel == NULL || rel_size == 0U) {
        return;
    }

    for (size_t i = 0; i < index->count; ++i) {
        if (strlen(index->items[i]) == rel_size &&
            memcmp(index->items[i], rel, rel_size) == 0) {
            if (required) {
                files->items[i].required = true;
            }

            return;
        }
    }

    char *owned = NULL;

    if (mano_text_copy(rel, rel_size, &owned) != MANO_OK) {
        return;
    }

    if (mano_list_reserve((void **)&files->items, &files->capacity,
                          files->count + 1U,
                          sizeof(mano_room_snapshot_file_t)) != MANO_OK ||
        !mano_snapshot_index_push(index, rel, rel_size)) {
        free(owned);
        return;
    }

    files->items[files->count++] = (mano_room_snapshot_file_t){owned, required};
}

static void mano_snapshot_fail(mano_snapshot_writer_t *writer,
                               mano_room_snapshot_status_t status,
                               const char *detail, size_t detail_size) {
    if (mano_snapshot_packer_failed(writer)) {
        return;
    }

    char *owned = NULL;

    if (mano_text_copy(detail, detail_size, &owned) != MANO_OK) {
        return;
    }

    writer->result.status = status;
    writer->result.detail = owned;
}

static bool mano_snapshot_add_entry(mano_snapshot_writer_t *writer,
                                    const char *name, size_t name_size,
                                    const uint8_t *bytes, size_t size,
                                    bool required, const char *rel,
                                    size_t rel_size) {
    if (writer->entries == NULL) {
        return false;
    }

    for (size_t i = 0; i < writer->names.count; ++i) {
        if (strlen(writer->names.items[i]) == name_size &&
            memcmp(writer->names.items[i], name, name_size) == 0) {
            return true;
        }
    }

    if (size == 0U) {
        if (required) {
            mano_snapshot_fail(writer, MANO_ROOM_SNAPSHOT_FILE_MISSING, rel,
                               rel_size);
        }

        return false;
    }

    if ((uint64_t)size > MANO_MAX_OFFER_BYTES) {
        if (required) {
            mano_snapshot_fail(writer, MANO_ROOM_SNAPSHOT_FILE_TOO_LARGE, rel,
                               rel_size);
        }

        return false;
    }

    if (mano_archive_entry_list_count(writer->entries) >=
        MANO_ROOM_SNAPSHOT_MAX_ENTRIES) {
        if (required) {
            mano_snapshot_fail(writer, MANO_ROOM_SNAPSHOT_TOO_MANY_FILES, rel,
                               rel_size);
        }

        return false;
    }

    if (writer->total > MANO_ROOM_SNAPSHOT_MAX_BYTES - size) {
        if (required) {
            mano_snapshot_fail(writer, MANO_ROOM_SNAPSHOT_TOTAL_TOO_LARGE, rel,
                               rel_size);
        }

        return false;
    }

    if (mano_archive_entry_list_append(writer->entries, name, name_size, bytes,
                                       size, NULL) != MANO_OK) {
        return false;
    }

    if (!mano_snapshot_index_push(&writer->names, name, name_size)) {
        return false;
    }

    writer->total += size;

    return true;
}

static bool mano_snapshot_add_json(const mano_snapshot_writer_t *writer,
                                   const char *name, size_t name_size,
                                   const mano_json_t *document, const char *rel,
                                   size_t rel_size) {
    const mano_text_result_t dumped = mano_json_dump(document);

    const bool added =
        dumped.status == MANO_OK &&
        mano_snapshot_add_entry(writer, name, name_size,
                                (const uint8_t *)dumped.text,
                                strlen(dumped.text), true, rel, rel_size);

    free(dumped.text);

    return added;
}

const mano_character_t *
mano_snapshot_packer_find_character(const mano_character_t *characters,
                                    size_t count, const char *id,
                                    size_t id_size) {
    if (characters == NULL || id == NULL || id_size == 0U) {
        return NULL;
    }

    for (size_t index = 0; index < count; ++index) {
        if (mano_text_equals(characters[index].id, id, id_size)) {
            return &characters[index];
        }
    }

    return NULL;
}

const mano_expression_t *mano_snapshot_packer_matched_expression(
    const mano_character_t *character, const char *wanted, size_t wanted_size) {
    if (character == NULL || wanted == NULL || wanted_size == 0U) {
        return NULL;
    }

    for (size_t index = 0; index < character->expressions.count; ++index) {
        const mano_expression_t *item = &character->expressions.items[index];

        if (mano_text_equals(item->name, wanted, wanted_size) ||
            mano_text_equals(item->sprite, wanted, wanted_size)) {
            return item;
        }
    }

    return NULL;
}

mano_status_t mano_snapshot_packer_referenced_characters(
    const mano_script_document_t *script, const mano_character_t *characters,
    size_t count, mano_character_ref_list_t *out) {
    if (script == NULL || out == NULL || (characters == NULL && count != 0U)) {
        return MANO_ERR_INVALID;
    }

    out->count = 0U;

    for (size_t scene = 0; scene < script->scenes.count; ++scene) {
        const mano_script_scene_entry_t *entry = &script->scenes.items[scene];

        for (size_t line = 0; line < entry->lines.count; ++line) {
            const mano_script_line_t *item = &entry->lines.items[line];

            const mano_character_t *speaker =
                mano_snapshot_packer_find_character(
                    characters, count, item->speaker,
                    item->speaker != NULL ? strlen(item->speaker) : 0U);

            bool already = false;

            for (size_t i = 0; i < out->count; ++i) {
                if (out->items[i] == speaker) {
                    already = true;
                    break;
                }
            }

            if (speaker != NULL && !already) {
                if (mano_list_reserve(
                        (void **)&out->items, &out->capacity, out->count + 1U,
                        sizeof(const mano_character_t *)) != MANO_OK) {
                    return MANO_ERR_ALLOC;
                }

                out->items[out->count++] = speaker;
            }

            for (size_t actor = 0; actor < item->actors.count; ++actor) {
                const char *id = item->actors.items[actor].character_id;

                const mano_character_t *found =
                    mano_snapshot_packer_find_character(
                        characters, count, id, id != NULL ? strlen(id) : 0U);

                already = false;

                for (size_t i = 0; i < out->count; ++i) {
                    if (out->items[i] == found) {
                        already = true;
                        break;
                    }
                }

                if (found != NULL && !already) {
                    if (mano_list_reserve((void **)&out->items, &out->capacity,
                                          out->count + 1U,
                                          sizeof(const mano_character_t *)) !=
                        MANO_OK) {
                        return MANO_ERR_ALLOC;
                    }

                    out->items[out->count++] = found;
                }
            }
        }
    }

    return MANO_OK;
}

static void
mano_snapshot_plan_bound_map(const mano_room_snapshot_file_list_t *files,
                             const mano_string_list_t *index,
                             const mano_map_t *map_data) {
    for (size_t i = 0; i < map_data->scenes.count; ++i) {
        const char *image = map_data->scenes.items[i].image;

        mano_snapshot_plan_file(files, index, image,
                                image != NULL ? strlen(image) : 0U, true);
    }

    for (size_t i = 0; i < map_data->musics.count; ++i) {
        const char *rel = map_data->musics.items[i].rel;

        mano_snapshot_plan_file(files, index, rel,
                                rel != NULL ? strlen(rel) : 0U, true);
    }

    const char *thumbnail = map_data->thumbnail;

    mano_snapshot_plan_file(files, index, thumbnail,
                            thumbnail != NULL ? strlen(thumbnail) : 0U, false);
}

static void mano_snapshot_plan_line(const mano_room_snapshot_file_list_t *files,
                                    const mano_string_list_t *index,
                                    const mano_script_line_t *line,
                                    const mano_character_t *characters,
                                    size_t count) {
    if (line->voice_ready) {
        mano_snapshot_plan_file(files, index, line->voice,
                                line->voice != NULL ? strlen(line->voice) : 0U,
                                true);
    }

    for (size_t i = 0; i < line->actors.count; ++i) {
        const mano_script_actor_t *actor = &line->actors.items[i];

        const mano_character_t *character = mano_snapshot_packer_find_character(
            characters, count, actor->character_id,
            actor->character_id != NULL ? strlen(actor->character_id) : 0U);

        const mano_expression_t *expression =
            character != NULL
                ? mano_snapshot_packer_matched_expression(
                      character, actor->expression,
                      actor->expression != NULL ? strlen(actor->expression)
                                                : 0U)
                : NULL;

        if (expression != NULL) {
            mano_snapshot_plan_file(
                files, index, expression->sprite,
                expression->sprite != NULL ? strlen(expression->sprite) : 0U,
                true);
        }
    }
}

static void
mano_snapshot_plan_character(const mano_room_snapshot_file_list_t *files,
                             const mano_string_list_t *index,
                             const mano_character_t *character) {
    mano_snapshot_plan_file(
        files, index, character->voice,
        character->voice != NULL ? strlen(character->voice) : 0U, false);

    for (size_t i = 0; i < character->expressions.count; ++i) {
        const char *sprite = character->expressions.items[i].sprite;

        mano_snapshot_plan_file(files, index, sprite,
                                sprite != NULL ? strlen(sprite) : 0U, false);
    }

    for (size_t i = 0; i < character->presets.count; ++i) {
        const char *voice = character->presets.items[i].voice;

        mano_snapshot_plan_file(files, index, voice,
                                voice != NULL ? strlen(voice) : 0U, false);
    }
}

mano_status_t mano_snapshot_packer_plan_files(
    const mano_script_document_t *script, const mano_map_t *bound_map,
    const mano_character_t *characters, size_t count,
    mano_room_snapshot_file_list_t *out) {
    if (script == NULL || out == NULL || (characters == NULL && count != 0U)) {
        return MANO_ERR_INVALID;
    }

    out->count = 0U;
    mano_string_list_t index = {NULL, 0U, 0U};

    if (bound_map != NULL) {
        mano_snapshot_plan_bound_map(out, &index, bound_map);
    }

    for (size_t scene = 0; scene < script->scenes.count; ++scene) {
        const mano_script_scene_entry_t *entry = &script->scenes.items[scene];

        for (size_t line = 0; line < entry->lines.count; ++line) {
            mano_snapshot_plan_line(out, &index, &entry->lines.items[line],
                                    characters, count);
        }
    }

    mano_character_ref_list_t referenced = {NULL, 0U, 0U};

    const mano_status_t status = mano_snapshot_packer_referenced_characters(
        script, characters, count, &referenced);

    if (status == MANO_OK) {
        for (size_t i = 0; i < referenced.count; ++i) {
            mano_snapshot_plan_character(out, &index, referenced.items[i]);
        }
    }

    mano_character_ref_list_destroy(&referenced);
    mano_string_list_destroy(&index);

    return status;
}

bool mano_snapshot_packer_failed(const mano_snapshot_writer_t *writer) {
    return writer == NULL || writer->result.status != MANO_ROOM_SNAPSHOT_OK;
}

static bool mano_snapshot_append_prefix(const mano_snapshot_writer_t *writer,
                                        const char *prefix, size_t prefix_size,
                                        const char *rel, size_t rel_size,
                                        const uint8_t *bytes, size_t size,
                                        bool required) {
    const size_t name_size = prefix_size + rel_size;
    char *name = malloc(name_size + 1U);

    if (name == NULL) {
        return false;
    }

    memcpy(name, prefix, prefix_size);
    memcpy(name + prefix_size, rel, rel_size);
    name[name_size] = '\0';

    const bool added = mano_snapshot_add_entry(writer, name, name_size, bytes,
                                               size, required, rel, rel_size);

    free(name);

    return added;
}

bool mano_snapshot_packer_add_snapshot_documents(
    const mano_snapshot_writer_t *writer, const mano_script_document_t *script,
    const mano_map_t *bound_map, const mano_character_t *characters,
    size_t count) {
    if (writer == NULL || script == NULL) {
        return false;
    }

    if (writer->entries == NULL) {
        mano_snapshot_writer_init(writer);
    }

    const char *data_prefix = MANO_SCRIPT_DATA_PREFIX;
    const size_t data_prefix_size = strlen(data_prefix);
    const char *script_id = script->id != NULL ? script->id : "";

    mano_json_t *manifest = mano_json_create_object();

    bool ok =
        manifest != NULL &&
        mano_json_set(manifest, "version", 7U, mano_json_create_number(1.0)) ==
            MANO_OK &&
        mano_json_set(manifest, "script_id", 9U,
                      mano_json_create_string(script_id, strlen(script_id))) ==
            MANO_OK &&
        mano_snapshot_add_json(writer, MANO_ROOM_SNAPSHOT_MANIFEST,
                               strlen(MANO_ROOM_SNAPSHOT_MANIFEST), manifest,
                               MANO_ROOM_SNAPSHOT_MANIFEST,
                               strlen(MANO_ROOM_SNAPSHOT_MANIFEST));

    mano_json_destroy(manifest);

    if (!ok) {
        return false;
    }

    const size_t script_rel_size =
        strlen("scripts/") + strlen(script_id) + strlen("/script.json");

    char *script_rel = malloc(script_rel_size + 1U);

    mano_json_t *script_json =
        ok ? mano_script_package_script_to_json(script) : NULL;

    if (script_rel != NULL && script_json != NULL) {
        memcpy(script_rel, "scripts/", strlen("scripts/"));
        memcpy(script_rel + strlen("scripts/"), script_id, strlen(script_id));

        memcpy(script_rel + strlen("scripts/") + strlen(script_id),
               "/script.json", strlen("/script.json") + 1U);

        const size_t name_size = data_prefix_size + script_rel_size;
        char *name = malloc(name_size + 1U);

        if (name != NULL) {
            memcpy(name, data_prefix, data_prefix_size);
            memcpy(name + data_prefix_size, script_rel, script_rel_size);
            name[name_size] = '\0';

            ok = mano_snapshot_add_json(writer, name, name_size, script_json,
                                        script_rel, script_rel_size);

            free(name);
        } else {
            ok = false;
        }
    } else {
        ok = false;
    }

    free(script_rel);
    mano_json_destroy(script_json);

    if (!ok || bound_map == NULL) {
        return ok;
    }

    const char *map_id = bound_map->id != NULL ? bound_map->id : "";

    const size_t map_rel_size =
        strlen("maps/") + strlen(map_id) + strlen("/map.json");

    char *map_rel = malloc(map_rel_size + 1U);

    mano_json_t *map_json =
        ok ? mano_script_package_map_to_json(bound_map) : NULL;

    if (map_rel != NULL && map_json != NULL) {
        memcpy(map_rel, "maps/", strlen("maps/"));
        memcpy(map_rel + strlen("maps/"), map_id, strlen(map_id));

        memcpy(map_rel + strlen("maps/") + strlen(map_id), "/map.json",
               strlen("/map.json") + 1U);

        const size_t name_size = data_prefix_size + map_rel_size;
        char *name = malloc(name_size + 1U);

        if (name != NULL) {
            memcpy(name, data_prefix, data_prefix_size);
            memcpy(name + data_prefix_size, map_rel, map_rel_size);
            name[name_size] = '\0';

            ok = mano_snapshot_add_json(writer, name, name_size, map_json,
                                        map_rel, map_rel_size);

            free(name);
        } else {
            ok = false;
        }
    } else {
        ok = false;
    }

    free(map_rel);
    mano_json_destroy(map_json);

    if (!ok) {
        return false;
    }

    mano_character_ref_list_t referenced = {NULL, 0U, 0U};

    if (mano_snapshot_packer_referenced_characters(script, characters, count,
                                                   &referenced) != MANO_OK) {
        mano_character_ref_list_destroy(&referenced);
        return false;
    }

    for (size_t index = 0; ok && index < referenced.count; ++index) {
        const char *id = referenced.items[index]->id != NULL
                             ? referenced.items[index]->id
                             : "";

        const size_t rel_size =
            strlen("characters/") + strlen(id) + strlen("/character.json");

        char *rel = malloc(rel_size + 1U);

        mano_json_t *document =
            rel != NULL
                ? mano_model_json_character_to_json(referenced.items[index])
                : NULL;

        if (document != NULL) {
            memcpy(rel, "characters/", strlen("characters/"));
            memcpy(rel + strlen("characters/"), id, strlen(id));

            memcpy(rel + strlen("characters/") + strlen(id), "/character.json",
                   strlen("/character.json") + 1U);

            const size_t name_size = data_prefix_size + rel_size;
            char *name = malloc(name_size + 1U);

            if (name != NULL) {
                memcpy(name, data_prefix, data_prefix_size);
                memcpy(name + data_prefix_size, rel, rel_size);
                name[name_size] = '\0';

                ok = mano_snapshot_add_json(writer, name, name_size, document,
                                            rel, rel_size);

                free(name);
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }

        free(rel);
        mano_json_destroy(document);
    }

    mano_character_ref_list_destroy(&referenced);

    return ok;
}

void mano_snapshot_packer_add_snapshot_file(
    const mano_snapshot_writer_t *writer,
    const mano_room_snapshot_source_t *source,
    const mano_room_snapshot_file_t *item) {
    if (writer == NULL || source == NULL || item == NULL || item->rel == NULL ||
        item->rel[0] == '\0') {
        return;
    }

    const char *data_prefix = MANO_SCRIPT_DATA_PREFIX;
    const size_t data_prefix_size = strlen(data_prefix);
    const size_t item_size = strlen(item->rel);

    if (mano_snapshot_index_has(&writer->names, item->rel, item_size)) {
        return;
    }

    if (!mano_archive_safe_relative(item->rel, item_size)) {
        if (item->required) {
            mano_snapshot_fail(writer, MANO_ROOM_SNAPSHOT_FILE_MISSING,
                               item->rel, item_size);
        }

        return;
    }

    const mano_text_result_t path =
        mano_file_join(source->user_dir,
                       source->user_dir != NULL ? strlen(source->user_dir) : 0U,
                       item->rel, item_size);

    if (path.status != MANO_OK) {
        return;
    }

    uint64_t file_size = 0U;

    const mano_status_t stat =
        mano_file_io_size(path.text, strlen(path.text), &file_size);

    mano_bytes_result_t bytes = {MANO_ERR_IO, NULL, 0U};

    if (stat == MANO_OK && file_size != 0U &&
        file_size <= MANO_MAX_OFFER_BYTES &&
        (item->required ||
         !(mano_archive_entry_list_count(writer->entries) >=
               MANO_ROOM_SNAPSHOT_MAX_ENTRIES ||
           writer->total > MANO_ROOM_SNAPSHOT_MAX_BYTES - (size_t)file_size))) {
        bytes = mano_file_io_read(path.text, strlen(path.text));
    }

    free(path.text);

    if (stat != MANO_OK || file_size == 0U || bytes.status != MANO_OK) {
        if (item->required) {
            mano_snapshot_fail(writer, MANO_ROOM_SNAPSHOT_FILE_MISSING,
                               item->rel, item_size);
        }

        free(bytes.data);
        return;
    }

    if (file_size > MANO_MAX_OFFER_BYTES) {
        if (item->required) {
            mano_snapshot_fail(writer, MANO_ROOM_SNAPSHOT_FILE_TOO_LARGE,
                               item->rel, item_size);
        }

        free(bytes.data);
        return;
    }

    (void)mano_snapshot_append_prefix(writer, data_prefix, data_prefix_size,
                                      item->rel, item_size, bytes.data,
                                      bytes.size, item->required);

    free(bytes.data);
}

mano_room_snapshot_result_t
mano_snapshot_packer_write_archive(const mano_snapshot_writer_t *writer,
                                   const char *output_path,
                                   size_t output_path_size) {
    if (writer == NULL || writer->entries == NULL || output_path == NULL) {
        return (mano_room_snapshot_result_t){MANO_ROOM_SNAPSHOT_WRITE_FAILED,
                                             NULL};
    }

    if (mano_archive_write(output_path, output_path_size, writer->entries) !=
        MANO_OK) {
        char *detail = NULL;
        (void)mano_text_copy(output_path, output_path_size, &detail);

        return (mano_room_snapshot_result_t){MANO_ROOM_SNAPSHOT_WRITE_FAILED,
                                             detail};
    }

    uint64_t written = 0U;

    if (mano_file_io_size(output_path, output_path_size, &written) != MANO_OK ||
        written == 0U || written > MANO_MAX_OFFER_BYTES) {
        char *detail = NULL;
        (void)mano_text_copy(output_path, output_path_size, &detail);

        return (mano_room_snapshot_result_t){
            written > MANO_MAX_OFFER_BYTES ? MANO_ROOM_SNAPSHOT_FILE_TOO_LARGE
                                           : MANO_ROOM_SNAPSHOT_WRITE_FAILED,
            detail};
    }

    return (mano_room_snapshot_result_t){MANO_ROOM_SNAPSHOT_OK, NULL};
}
