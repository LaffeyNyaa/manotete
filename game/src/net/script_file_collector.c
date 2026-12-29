#include "manotete/game/net/script_file_collector.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/game/net/net_collections.h"

void mano_script_collector_append_file(mano_script_publish_file_list_t *files,
                                       uint8_t kind, const char *rel,
                                       size_t rel_size, const char *path,
                                       size_t path_size) {
    if (files == NULL || rel == NULL || rel_size == 0U) {
        return;
    }

    for (size_t index = 0U; index < files->count; ++index) {
        if (strlen(files->items[index].rel) == rel_size &&
            memcmp(files->items[index].rel, rel, rel_size) == 0) {
            return;
        }
    }

    mano_script_publish_file_t file;
    memset(&file, 0, sizeof(file));
    file.kind = kind;
    file.rel = mano_net_str_dup(rel, rel_size);
    file.path = mano_net_str_dup(path, path_size);

    if (file.rel != NULL) {
        MANO_NET_LIST_PUSH(files, file);
    } else {
        free(file.path);
    }
}

void mano_script_collector_append_actor_sprite(
    const void *store, mano_script_publish_file_list_t *files,
    const char *sprite, size_t sprite_size) {
    (void)store;

    mano_script_collector_append_file(files, MANO_RESOURCE_CHARACTER_SPRITE,
                                      sprite, sprite_size, NULL, 0U);
}

void mano_script_collector_line_files(const void *store,
                                      mano_script_publish_file_list_t *files,
                                      const mano_server_script_line_t *line) {
    if (line == NULL || files == NULL) {
        return;
    }

    if (line->background != NULL) {
        mano_script_collector_append_file(files, MANO_RESOURCE_MAP_SCENE,
                                          line->background,
                                          strlen(line->background), NULL, 0U);
    }

    if (line->voice != NULL) {
        mano_script_collector_append_file(files, MANO_RESOURCE_SCRIPT_VOICE,
                                          line->voice, strlen(line->voice),
                                          NULL, 0U);
    }

    for (size_t index = 0U; index < line->actors.count; ++index) {
        const char *sprite = line->actors.items[index].sprite;

        if (sprite != NULL) {
            mano_script_collector_append_actor_sprite(store, files, sprite,
                                                      strlen(sprite));
        }
    }
}
