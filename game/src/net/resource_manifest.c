#include "manotete/game/net/resource_manifest.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/game/net/net_collections.h"

void mano_manifest_file_list_destroy(mano_manifest_file_list_t *files) {
    if (files == NULL) {
        return;
    }

    for (size_t index = 0U; index < files->count; ++index) {
        free(files->items[index].rel);
    }

    MANO_NET_LIST_DESTROY(files);
}

static char *join_rel(const char *prefix, const char *id, size_t id_size,
                      const char *suffix) {
    size_t needed = strlen(prefix) + id_size + strlen(suffix) + 1U;
    char *out = malloc(needed);

    if (out == NULL) {
        return NULL;
    }

    size_t used = 0U;
    memcpy(out + used, prefix, strlen(prefix));
    used += strlen(prefix);
    memcpy(out + used, id, id_size);
    used += id_size;
    memcpy(out + used, suffix, strlen(suffix));
    used += strlen(suffix);
    out[used] = '\0';
    return out;
}

char *mano_character_json_rel(const char *id, size_t id_size) {
    return join_rel("characters/", id, id_size, "/character.json");
}

char *mano_map_json_rel(const char *id, size_t id_size) {
    return join_rel("maps/", id, id_size, "/map.json");
}

char *mano_script_json_rel(const char *id, size_t id_size) {
    return join_rel("scripts/", id, id_size, "/script.json");
}

static void append(mano_manifest_file_list_t *files, uint8_t kind,
                   const char *rel, size_t rel_size) {
    if (rel == NULL || rel_size == 0U) {
        return;
    }

    char *copy = mano_net_str_dup(rel, rel_size);

    if (copy == NULL) {
        return;
    }

    mano_manifest_file_t file = {kind, copy};
    MANO_NET_LIST_PUSH(files, file);
}

mano_manifest_file_list_t
mano_character_manifest(const mano_character_t *character_data) {
    mano_manifest_file_list_t files = {0};

    if (character_data == NULL || character_data->id == NULL) {
        return files;
    }

    const size_t id_size = strlen(character_data->id);
    char *root = mano_character_json_rel(character_data->id, id_size);

    append(&files, MANO_RESOURCE_CHARACTER_JSON, root,
           root != NULL ? strlen(root) : 0U);

    free(root);

    for (size_t index = 0U; index < character_data->expressions.count;
         ++index) {
        const char *sprite = character_data->expressions.items[index].sprite;

        append(&files, MANO_RESOURCE_CHARACTER_SPRITE, sprite,
               sprite != NULL ? strlen(sprite) : 0U);
    }

    append(&files, MANO_RESOURCE_CHARACTER_VOICE, character_data->voice,
           character_data->voice != NULL ? strlen(character_data->voice) : 0U);

    for (size_t index = 0U; index < character_data->presets.count; ++index) {
        const char *voice = character_data->presets.items[index].voice;

        append(&files, MANO_RESOURCE_CHARACTER_PRESET_VOICE, voice,
               voice != NULL ? strlen(voice) : 0U);
    }

    return files;
}

mano_manifest_file_list_t mano_room_manifest(const mano_map_t *map_data) {
    mano_manifest_file_list_t files = {0};

    if (map_data == NULL || map_data->id == NULL) {
        return files;
    }

    const size_t id_size = strlen(map_data->id);
    char *root = mano_map_json_rel(map_data->id, id_size);

    append(&files, MANO_RESOURCE_MAP_JSON, root,
           root != NULL ? strlen(root) : 0U);

    free(root);

    append(&files, MANO_RESOURCE_MAP_THUMBNAIL, map_data->thumbnail,
           map_data->thumbnail != NULL ? strlen(map_data->thumbnail) : 0U);

    for (size_t index = 0U; index < map_data->scenes.count; ++index) {
        const char *image = map_data->scenes.items[index].image;

        append(&files, MANO_RESOURCE_MAP_SCENE, image,
               image != NULL ? strlen(image) : 0U);
    }

    for (size_t index = 0U; index < map_data->musics.count; ++index) {
        const char *rel = map_data->musics.items[index].rel;

        append(&files, MANO_RESOURCE_MAP_MUSIC, rel,
               rel != NULL ? strlen(rel) : 0U);
    }

    return files;
}
