#ifndef MANO_GAME_UI_SCRIPT_EXPORT_OPTION_LABELS_H
#define MANO_GAME_UI_SCRIPT_EXPORT_OPTION_LABELS_H

#include "manotete/engine/core/status.h"
#include "manotete/game/core/text_list_types.h"

/// The two formatted dropdown label lists, kept together because the settings
/// dialog always asks for both at once. The caller releases both lists with
/// `mano_text_list_destroy`.
typedef struct mano_script_export_option_labels {
    mano_text_list_t resolutions;
    mano_text_list_t frame_rates;
} mano_script_export_option_labels_t;

/// Formats the resolution and frame rate labels in the current language.
/// @return OK and the owned labels, or ERR_ALLOC.
mano_status_t
mano_script_export_option_labels(mano_script_export_option_labels_t *out);

#endif // MANO_GAME_UI_SCRIPT_EXPORT_OPTION_LABELS_H
