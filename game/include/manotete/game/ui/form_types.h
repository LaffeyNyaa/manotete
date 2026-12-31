#ifndef MANO_GAME_UI_FORM_TYPES_H
#define MANO_GAME_UI_FORM_TYPES_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/text_buffer_types.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"

typedef struct mano_game mano_game_t;

typedef struct mano_panel_block mano_panel_block_t;

/// Resolves the label shown on a dropdown's value button.
/// @param selected Selected option index.
/// @param user Borrowed context supplied by the caller.
/// @return NUL-terminated label text, or NULL for none.
typedef const char *(*mano_dropdown_shown_fn)(int selected, void *user);

/// Runs just before the dropdown panel is queued; returning false skips the
/// panel phase for this frame.
typedef bool (*mano_dropdown_before_panel_fn)(void *user);

/// Called with the index picked from an open dropdown panel.
typedef void (*mano_dropdown_pick_fn)(int index, void *user);

/// The label and control halves of one form row.
typedef struct mano_row_boxes {
    mano_rect_t label;
    mano_rect_t control;
} mano_row_boxes_t;

/// The label's width share of a row.
typedef struct mano_row_share {
    float value;
} mano_row_share_t;

/// One full-width checkbox row: a label and a band that toggles the value.
typedef struct mano_toggle_row_look {
    mano_widget_id_t row_id;
    mano_widget_id_t box_id;
    const char *label;
    size_t label_size;
    bool value;
    bool enabled;
    float opacity;
    float caption_shift;
} mano_toggle_row_look_t;

/// The open flag and current option of one dropdown field.
typedef struct mano_dropdown_state {
    bool open;
    bool has_selected;
    size_t selected;
} mano_dropdown_state_t;

/// Presentation of a dropdown field: optional custom label, a hook drawn
/// between the button and the panel, the enabled gate and the fade.
typedef struct mano_dropdown_look {
    mano_dropdown_shown_fn shown;
    void *shown_user;
    mano_dropdown_before_panel_fn before_panel;
    void *before_panel_user;
    bool enabled;
    float opacity;
} mano_dropdown_look_t;

/// One whole dropdown field to draw: its options and state, the pick
/// callback, the panel's input cover, its presentation and, optionally, the
/// panel area reported back for callers that size a surrounding layout.
typedef struct mano_dropdown_field_spec {
    mano_widget_id_t id;
    mano_rect_t value_box;
    const char *const *options;
    size_t count;
    mano_dropdown_state_t *state;
    mano_dropdown_pick_fn on_pick;
    void *pick_user;
    mano_panel_block_t *covered;
    mano_dropdown_look_t look;

    /// Receives the option panel box while the panel is open or fading out;
    /// optional and left untouched when the panel is closed.
    mano_rect_t *panel_area;
} mano_dropdown_field_spec_t;

/// Which button of a dialog footer completed a press.
typedef enum mano_dialog_action {
    MANO_DIALOG_ACTION_NONE = 0,
    MANO_DIALOG_ACTION_CONFIRM,
    MANO_DIALOG_ACTION_CANCEL
} mano_dialog_action_t;

/// The confirm and cancel labels of a dialog footer.
typedef struct mano_dialog_labels {
    const char *confirm;
    size_t confirm_size;
    const char *cancel;
    size_t cancel_size;
} mano_dialog_labels_t;

/// The footer buttons' emphasis, enabled gate and fade.
typedef struct mano_dialog_look {
    bool confirm_primary;
    bool confirm_danger;
    bool confirm_enabled;
    float opacity;
} mano_dialog_look_t;

/// What committing a renamed field needs: the edit buffer, the stored name and
/// id it is compared against, the error title, and the callbacks that perform
/// the rename and follow up once it succeeded.
typedef struct mano_rename_commit {
    char *buffer;
    size_t capacity;
    char *inline_message;
    size_t inline_message_capacity;
    const char *stored;
    size_t stored_size;
    const char *stored_name;
    size_t stored_name_size;
    const char *stored_id;
    size_t stored_id_size;
    const char *title_key;
    size_t title_key_size;
    const char *(*rename)(const char *value, size_t value_size, void *user);
    void (*succeeded)(const char *old_id, size_t old_id_size, void *user);
    void *user;
} mano_rename_commit_t;

#endif // MANO_GAME_UI_FORM_TYPES_H
