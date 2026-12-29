#ifndef MANO_GAME_NET_SCRIPT_FILE_COLLECTOR_H
#define MANO_GAME_NET_SCRIPT_FILE_COLLECTOR_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/game/net/script_host_types.h"

/// Appends one resource file to `files` when its relative path is non-empty.
void mano_script_collector_append_file(mano_script_publish_file_list_t *files,
                                       uint8_t kind, const char *rel,
                                       size_t rel_size, const char *path,
                                       size_t path_size);

/// Appends one staged actor's sprite file from `store`.
void mano_script_collector_append_actor_sprite(
    const void *store, mano_script_publish_file_list_t *files,
    const char *sprite, size_t sprite_size);

/// Collects every file one flattened script line needs: background, speaker
/// voice, staged actor sprites and music track.
void mano_script_collector_line_files(const void *store,
                                      mano_script_publish_file_list_t *files,
                                      const mano_server_script_line_t *line);

#endif // MANO_GAME_NET_SCRIPT_FILE_COLLECTOR_H
