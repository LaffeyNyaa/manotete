#ifndef MANO_GAME_DATA_SCRIPT_TYPES_H
#define MANO_GAME_DATA_SCRIPT_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/game/data/model_types.h"
#include "manotete/game/data/store_types.h"
#include "manotete/game/data/tone.h"

/// Speaking characters one dialogue can hold.
#define MANO_SCRIPT_ACTOR_LIMIT 3U

/// The integer script JSON stores for a scene entry bound to no map scene; in
/// memory the entry keeps a separate presence flag instead.
#define MANO_NO_MAP_SCENE_VALUE (-1)

/// One speaking character standing in a script line.
typedef struct mano_script_actor {
    char *character_id;
    char *expression;
    int position;
} mano_script_actor_t;

/// The actors one script line names, in menu order.
typedef struct mano_script_actor_list {
    mano_script_actor_t *items;
    size_t count;
    size_t capacity;
} mano_script_actor_list_t;

/// One spoken line. The delivery tone is chosen for the line itself.
typedef struct mano_script_line {
    char *text;
    char *speaker;
    char *spoken_text;
    char *voice;
    bool voice_ready;
    mano_tts_tone_t tone;
    char *music_id;
    mano_script_actor_list_t actors;
} mano_script_line_t;

/// The lines one script scene holds, in playback order.
typedef struct mano_script_line_list {
    mano_script_line_t *items;
    size_t count;
    size_t capacity;
} mano_script_line_list_t;

/// One scene of a script document.
typedef struct mano_script_scene_entry {
    char *name;

    /// The bound map scene; `has_map_scene` is false when unbound.
    bool has_map_scene;

    int map_scene;

    /// The bound scene's indoor echo captured when this entry was bound or the
    /// scene's echo switch changed. Playback reads only this snapshot.
    bool indoor_echo;

    mano_script_line_list_t lines;
} mano_script_scene_entry_t;

/// The scenes one script holds, in playback order.
typedef struct mano_script_scene_list {
    mano_script_scene_entry_t *items;
    size_t count;
    size_t capacity;
} mano_script_scene_list_t;

/// The character and map state a script captured when it last saved. A
/// receiving device plays the script from this snapshot even without the
/// matching library entries.
typedef struct mano_script_snapshot {
    mano_character_list_t characters;

    /// The captured bound map; `has_bound_map` is false when the script binds
    /// no map or none could be captured.
    bool has_bound_map;

    mano_map_t bound_map;
} mano_script_snapshot_t;

/// One stored script document.
typedef struct mano_script_document {
    char *id;
    char *name;
    char *map_id;
    mano_script_scene_list_t scenes;
    mano_script_snapshot_t snapshot;
} mano_script_document_t;

/// The scripts one store keeps, in library order.
typedef struct mano_script_list {
    mano_script_document_t *items;
    size_t count;
    size_t capacity;
} mano_script_list_t;

/// Distinct owned asset paths, relative to the user directory, in
/// first-reference order; release every entry with `free`, then `items` with
/// `free`.
typedef struct mano_asset_list {
    char **items;
    size_t count;
    size_t capacity;
} mano_asset_list_t;

#endif // MANO_GAME_DATA_SCRIPT_TYPES_H
