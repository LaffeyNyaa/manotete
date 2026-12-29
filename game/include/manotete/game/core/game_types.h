#ifndef MANO_GAME_CORE_GAME_TYPES_H
#define MANO_GAME_CORE_GAME_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/media/audio.h"
#include "manotete/engine/platform/app.h"
#include "manotete/engine/ui/context.h"
#include "manotete/game/core/text_list_types.h"
#include "manotete/game/data/model_types.h"

/// Size of the fixed text buffers that hold editor dialog messages.
#define MANO_GAME_MESSAGE_CAPACITY 160U

/// What a pending delete confirmation removes.
typedef enum mano_delete_kind {
    MANO_DELETE_KIND_NONE = 0,
    MANO_DELETE_KIND_CHARACTER,
    MANO_DELETE_KIND_MAP,
    MANO_DELETE_KIND_EXPRESSION,
    MANO_DELETE_KIND_SCENE,
} mano_delete_kind_t;

/// External engine services and the version string a game instance needs.
typedef struct mano_game_config {
    mano_app_t *app;
    mano_renderer_t *gpu;
    mano_context_t *ui;
    mano_audio_t *audio;
    const char *version;
} mano_game_config_t;

/// One remembered storey per map id.
typedef struct mano_map_floor_memory_entry {
    char *map_id;
    float floor_y;
} mano_map_floor_memory_entry_t;

/// Owned storey memories, in map order.
typedef struct mano_map_floor_memory {
    mano_map_floor_memory_entry_t *items;
    size_t count;
    size_t capacity;
} mano_map_floor_memory_t;

/// Releases every map id owned by `memory` and zeroes it.
void mano_map_floor_memory_destroy(mano_map_floor_memory_t *memory);

/// Finds the remembered storey of `map_id`, or false when none was stored.
bool mano_map_floor_memory_get(const mano_map_floor_memory_t *memory,
                               const char *map_id, float *out_y);

/// Remembers the storey of `map_id`, replacing any previous entry.
bool mano_map_floor_memory_set(mano_map_floor_memory_t *memory,
                               const char *map_id, float y);

/// Editable state of the character editor dialogs.
typedef struct mano_character_editor_state {
    size_t character_index;
    bool expression_modal_open;
    bool expression_is_new;
    size_t expression_index;
    char expression_name[MANO_NAME_CAPACITY];
    char expression_sprite[MANO_PATH_CAPACITY];
    bool expression_non_humanoid;
    bool terms_modal_open;
    mano_text_list_t terms_snapshot;
    char message[MANO_GAME_MESSAGE_CAPACITY];
    bool presets_modal_open;
    mano_text_list_t presets_snapshot;
    mano_text_list_t presets_created_voices;
    char preset_voice_target[MANO_NAME_CAPACITY];
    char presets_message[MANO_GAME_MESSAGE_CAPACITY];
    bool tone_modal_open;
    char tone_voice_snapshot[MANO_PATH_CAPACITY];
    char tone_fish_snapshot[MANO_PATH_CAPACITY];
} mano_character_editor_state_t;

/// Initializes an empty character editor state.
void mano_character_editor_state_init(mano_character_editor_state_t *state);

/// Releases every owned string list of `state`.
void mano_character_editor_state_destroy(mano_character_editor_state_t *state);

/// Editable state of the map and scene editors.
typedef struct mano_map_editor_state {
    size_t map_index;
    bool has_floor_y;
    float floor_y;
    float zoom;
    float zoom_shown;
    float zoom_anchor_x;
    float zoom_anchor_y;
    float pan_x;
    float pan_y;
    bool panning;
    float drag_mouse_x;
    float drag_mouse_y;
    bool context_menu_open;
    float context_menu_x;
    float context_menu_y;
    float context_world_x;
    float context_world_z;
    bool has_context_scene_index;
    int context_scene_index;
    bool music_modal_open;
    bool has_music_preview_index;
    size_t music_preview_index;
    size_t scene_index;
    bool adjacent_add_open;
    size_t adjacent_add_index;
    mano_map_floor_memory_t floor_memory;
    char message[MANO_GAME_MESSAGE_CAPACITY];
} mano_map_editor_state_t;

/// Initializes an empty map editor state.
void mano_map_editor_state_init(mano_map_editor_state_t *state);

/// Releases every owned entry of `state`.
void mano_map_editor_state_destroy(mano_map_editor_state_t *state);

/// Editable state of the script editor.
typedef struct mano_script_editor_state {
    size_t script_index;
    char message[MANO_GAME_MESSAGE_CAPACITY];
} mano_script_editor_state_t;

/// Initializes an empty script editor state.
void mano_script_editor_state_init(mano_script_editor_state_t *state);

#endif // MANO_GAME_CORE_GAME_TYPES_H
