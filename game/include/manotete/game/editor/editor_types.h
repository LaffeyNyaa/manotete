#ifndef MANO_GAME_EDITOR_EDITOR_TYPES_H
#define MANO_GAME_EDITOR_EDITOR_TYPES_H

#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/game/core/dialog_host_types.h"

/// Editor layout and voice-import bounds.
#define MANO_EDITOR_MAP_SCALE 80.0F
#define MANO_EDITOR_MAP_TOP 58.0F
#define MANO_EDITOR_ZOOM_MIN 0.4F
#define MANO_EDITOR_ZOOM_MAX 3.0F
#define MANO_EDITOR_ZOOM_STEP 1.12F
#define MANO_EDITOR_ZOOM_EASE_RATE 14.0F
#define MANO_EDITOR_SCENE_CARD_WIDTH 160.0F
#define MANO_EDITOR_SCENE_CARD_HEIGHT 96.0F

/// Card label metrics at zoom 1 in dp: layout is baked at zoom_max and the
/// canvas scales down, keeping labels crisp on downscale.
#define MANO_EDITOR_CARD_LABEL_SIZE 18.0F
#define MANO_EDITOR_CARD_LABEL_BAR 28.0F
#define MANO_EDITOR_CARD_YAW_CHIP 18.0F
#define MANO_EDITOR_CARD_YAW_GLYPH 12.0F
#define MANO_EDITOR_CARD_YAW_TOP 4.0F
#define MANO_EDITOR_CARD_YAW_RIGHT 6.0F

#define MANO_EDITOR_LINK_GAP 14.0F
#define MANO_EDITOR_MAX_VOICE_BYTES (10ULL * 1024ULL * 1024ULL)

/// The two fixed parts of a generated asset name,
/// `<prefix>_<number>.<extension>`.
typedef struct mano_file_name_parts {
    const char *prefix;
    size_t prefix_size;
    const char *extension;
    size_t extension_size;
} mano_file_name_parts_t;

/// A file conversion carried out off the main thread. Every text pointer is
/// owned, NUL-terminated and NULL when empty; `finished` is stored by the
/// worker last so the main thread can identify this job in the shared pool.
typedef struct mano_import_job {
    mano_dialog_kind_t kind;
    char *source;
    char *target;
    size_t owner_index;
    size_t script_index;
    size_t slot_index;
    char *preset_name;
    char *label;
    float gain;
    bool ok;
    char *failure;
    atomic_bool finished;
} mano_import_job_t;

#endif // MANO_GAME_EDITOR_EDITOR_TYPES_H
