#ifndef MANO_GAME_NET_RESOURCE_MANIFEST_H
#define MANO_GAME_NET_RESOURCE_MANIFEST_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/game/data/model_types.h"
#include "manotete/game/net/resource_manifest_types.h"

/// @return malloc'ed "characters/<id>/character.json"; caller frees.
char *mano_character_json_rel(const char *id, size_t id_size);

/// @return malloc'ed "maps/<id>/map.json"; caller frees.
char *mano_map_json_rel(const char *id, size_t id_size);

/// @return malloc'ed "scripts/<id>/script.json"; caller frees.
char *mano_script_json_rel(const char *id, size_t id_size);

/// Every file one character's package carries, its document first.
mano_manifest_file_list_t
mano_character_manifest(const mano_character_t *character_data);

/// Every file one map's package carries, its document first.
mano_manifest_file_list_t mano_room_manifest(const mano_map_t *map_data);

#endif // MANO_GAME_NET_RESOURCE_MANIFEST_H
