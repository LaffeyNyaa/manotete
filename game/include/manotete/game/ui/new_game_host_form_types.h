#ifndef MANO_GAME_UI_NEW_GAME_HOST_FORM_TYPES_H
#define MANO_GAME_UI_NEW_GAME_HOST_FORM_TYPES_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/types.h"

/// The three texts of one voice row, kept together so a call site cannot mix
/// a row's label with its button captions.
typedef struct mano_voice_row_texts {
    const char *label;
    size_t label_size;
    const char *online;
    size_t online_size;
    const char *config;
    size_t config_size;
} mano_voice_row_texts_t;

/// The widget ids of one voice row.
typedef struct mano_voice_row_widgets {
    mano_widget_id_t main_id;
    mano_widget_id_t online_id;
    mano_widget_id_t config_id;
} mano_voice_row_widgets_t;

/// The checkbox states of one voice row.
typedef struct mano_voice_row_flags {
    bool checked;
    bool online_checked;
    bool online_enabled;
    bool config_enabled;
    bool primary_enabled;
} mano_voice_row_flags_t;

#endif // MANO_GAME_UI_NEW_GAME_HOST_FORM_TYPES_H
