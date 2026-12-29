#ifndef MANO_GAME_UI_SCRIPT_EDIT_CHROME_H
#define MANO_GAME_UI_SCRIPT_EDIT_CHROME_H

#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/text_list_types.h"

/// The chrome subset of `mano_button_style`: which accent the button wears,
/// whether it is destructive, whether it takes input, and its font size.
typedef struct mano_script_chrome_look {
    bool primary;
    bool danger;
    bool enabled;
    int size;
} mano_script_chrome_look_t;

/// The insets a dropdown keeps for its label text and arrow.
typedef struct mano_script_dropdown_insets {
    float pad_left;
    float pad_right;
    float arrow_right;
} mano_script_dropdown_insets_t;

#define MANO_SCRIPT_DEFAULT_DROPDOWN_INSETS                                    \
    ((mano_script_dropdown_insets_t){10.0F, 26.0F, 8.0F})

/// The scroll region a dropdown lives in and the control that region clips.
typedef struct mano_script_dropdown_clip {
    mano_rect_t view;
    mano_rect_t value_box;
} mano_script_dropdown_clip_t;

/// Callback applying a picked dropdown option.
typedef void (*mano_script_pick_fn)(int index, void *user);

/// @return The localized text of `key`, or `key` when no entry exists.
const char *mano_script_tr(const char *key);

/// Formats the localized printf template `key`; the caller frees `text`.
mano_text_result_t mano_script_format(const char *key, ...);

/// Formats the localized printf template `key` from `args`.
mano_text_result_t mano_script_format_va(const char *key, va_list args);

/// Closes a dropdown whose control a scroll region has clipped away.
void mano_script_edit_chrome_close_scrolled_dropdown(
    const mano_script_dropdown_clip_t *clip, bool *open);

/// Draws one chrome button and reports whether it was activated.
bool mano_script_edit_chrome_button(mano_frame_t *frame, mano_widget_id_t id,
                                    mano_rect_t box, const char *label,
                                    size_t label_size, float alpha,
                                    mano_script_chrome_look_t look);

/// Draws one themed dropdown that fades with the chrome.
void mano_script_edit_chrome_dropdown(
    mano_frame_t *frame, mano_widget_id_t id, mano_rect_t box,
    const mano_text_list_t *options, int selected, bool *open, float alpha,
    mano_script_pick_fn on_pick, void *user, bool enabled, bool centered,
    mano_script_dropdown_insets_t insets, mano_rect_t *panel_area);

/// Draws a section title and returns the height it used.
float mano_script_edit_chrome_section_title(mano_frame_t *frame,
                                            mano_rect_t box, const char *title,
                                            size_t title_size, float alpha);

#endif // MANO_GAME_UI_SCRIPT_EDIT_CHROME_H
