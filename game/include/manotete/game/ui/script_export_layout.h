#ifndef MANO_GAME_UI_SCRIPT_EXPORT_LAYOUT_H
#define MANO_GAME_UI_SCRIPT_EXPORT_LAYOUT_H

#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/ui/form.h"

/// Gap both export dialogs keep between their last content row and the footer.
#define MANO_SCRIPT_EXPORT_FOOTER_GAP 16.0F

/// Width and height of the settings dialog, measured to fit three labelled
/// dropdown rows.
#define MANO_SCRIPT_EXPORT_SETTINGS_WIDTH 600.0F
#define MANO_SCRIPT_EXPORT_SETTINGS_HEIGHT                                     \
    (MANO_FORM_DIALOG_CONTENT_TOP + MANO_FORM_ROW_GAP +                        \
     (3.0F * (MANO_ROW_HEIGHT + MANO_FORM_ROW_GAP)) +                          \
     MANO_SCRIPT_EXPORT_FOOTER_GAP + MANO_THEME_MODAL_FOOTER_HEIGHT +          \
     MANO_FORM_DIALOG_PADDING + MANO_THEME_STROKE)

/// Width of the progress dialog.
#define MANO_SCRIPT_EXPORT_PROGRESS_WIDTH 520.0F

/// The job caps its own progress just below one while the encoder still drains
/// frames, so the shares below split the bar without ever moving it backwards.
#define MANO_SCRIPT_EXPORT_RENDERING_COMPLETE 0.99F
#define MANO_SCRIPT_EXPORT_PREPARING_SHARE 0.08F
#define MANO_SCRIPT_EXPORT_RENDERING_SHARE 0.86F
#define MANO_SCRIPT_EXPORT_FINISHING_SHARE 0.06F

#define MANO_SCRIPT_EXPORT_RESOLUTION_COUNT 6
#define MANO_SCRIPT_EXPORT_FRAME_RATE_COUNT 3

extern const int
    mano_script_export_resolutions[MANO_SCRIPT_EXPORT_RESOLUTION_COUNT][2];

extern const int
    mano_script_export_frame_rates[MANO_SCRIPT_EXPORT_FRAME_RATE_COUNT];

#endif // MANO_GAME_UI_SCRIPT_EXPORT_LAYOUT_H
