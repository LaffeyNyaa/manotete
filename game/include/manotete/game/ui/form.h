#ifndef MANO_GAME_UI_FORM_H
#define MANO_GAME_UI_FORM_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/text_buffer_types.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"

/// Vertical space between the rows of a form.
#define MANO_FORM_ROW_GAP 12.0F

/// Height reserved for a section heading.
#define MANO_FORM_SECTION_HEIGHT 26.0F

#define MANO_FORM_DIALOG_PADDING 20.0F

#define MANO_FORM_DIALOG_TITLE_HEIGHT 27.0F

#define MANO_FORM_DIALOG_TITLE_PADDING 10.0F

/// Top of a dialog's content area, past its padding, title and divider.
#define MANO_FORM_DIALOG_CONTENT_TOP                                           \
    (MANO_FORM_DIALOG_PADDING + MANO_FORM_DIALOG_TITLE_HEIGHT +                \
     MANO_FORM_DIALOG_TITLE_PADDING + (MANO_THEME_STROKE * 2.0F))

typedef struct mano_game mano_game_t;

typedef struct mano_panel_block mano_panel_block_t;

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

/// Formats `reason` with `name` as the localized rejection message.
/// @return OK and the owned message, which the caller frees.
mano_text_result_t mano_form_rename_error_text(const char *reason,
                                               size_t reason_size,
                                               const char *name,
                                               size_t name_size);

/// Reports a rejected rename under `title_key` through the game's error dialog.
void mano_form_report_name_error(mano_game_t *game, const char *title_key,
                                 size_t title_key_size, const char *reason,
                                 size_t reason_size, const char *name,
                                 size_t name_size);

/// Validates and commits a rename field; reports rejections through the error
/// dialog and restores the stored name in the buffer on failure.
/// @return True when a rename succeeded.
bool mano_form_commit_rename_field(mano_game_t *game,
                                   const mano_rename_commit_t *commit);

/// Splits the row starting at `top`; `share` is the label's width share.
mano_row_boxes_t mano_form_split_row(mano_rect_t area, float top,
                                     mano_row_share_t share);

/// @return The box an image of `aspect` fills inside `box` without cropping.
mano_rect_t mano_form_contain_box(mano_rect_t box, float aspect);

/// Draws the row and reports whether a press flipped its value.
bool mano_form_toggle_row(mano_frame_t *frame, mano_row_boxes_t row,
                          mano_toggle_row_look_t look);

/// Draws one section heading at `top`.
void mano_form_section_title(mano_frame_t *frame, mano_rect_t area, float top,
                             const char *text, size_t text_size);

/// Draws one line of text vertically centered in `box`, eliding overflow.
void mano_form_elided_label(mano_frame_t *frame, mano_rect_t box,
                            const char *text, size_t text_size, int size,
                            mano_color_t tint, mano_text_align_t align);

/// Draws a password text field and reports what it consumed.
mano_text_input_result_t
mano_form_password_field(mano_frame_t *frame, mano_widget_id_t id,
                         mano_rect_t box, mano_text_buffer_t *text,
                         size_t max_length, float opacity);

/// Advances the open animation of a dropdown and returns the reveal in [0, 1].
float mano_form_dropdown_reveal(mano_frame_t *frame, mano_widget_id_t id,
                                bool open);

/// Runs a dropdown's open animation and queues its option panel from a borrowed
/// list of `count` NUL-terminated option strings.
/// @return Picked index, or -1 while nothing was picked.
int mano_form_dropdown_animated(mano_frame_t *frame, mano_widget_id_t id,
                                mano_rect_t value_box,
                                const char *const *options, size_t count,
                                mano_dropdown_state_t *state, float opacity);

/// Draws a dropdown field whose option list lives for the whole frame.
void mano_form_dropdown_field(mano_frame_t *frame, mano_widget_id_t id,
                              mano_rect_t value_box, const char *const *options,
                              size_t count, mano_dropdown_state_t *state,
                              mano_dropdown_pick_fn on_pick, void *user,
                              bool enabled, float opacity);

/// Draws the full dropdown field with an input cover and custom look.
void mano_form_dropdown_field_covered(mano_frame_t *frame, mano_widget_id_t id,
                                      mano_rect_t value_box,
                                      const char *const *options, size_t count,
                                      mano_dropdown_state_t *state,
                                      mano_dropdown_pick_fn on_pick, void *user,
                                      mano_panel_block_t *covered,
                                      mano_dropdown_look_t look);

/// Queues an owned copy of `options` as a dropdown option panel popup.
/// @return True when the popup was queued; false on allocation failure.
bool mano_form_queue_option_popup(mano_frame_t *frame, mano_widget_id_t id,
                                  mano_rect_t value_box,
                                  const char *const *options, size_t count,
                                  float reveal, float opacity, size_t selected,
                                  bool appear);

/// Draws a modal panel with its title bar and divider; returns the content
/// area.
mano_rect_t mano_form_dialog_panel(mano_frame_t *frame, mano_rect_t box,
                                   const char *title, size_t title_size,
                                   float opacity);

/// Draws the Confirm and Cancel buttons of a dialog footer, confirm first.
mano_dialog_action_t mano_form_dialog_footer(mano_frame_t *frame,
                                             mano_rect_t area,
                                             mano_dialog_labels_t labels,
                                             mano_dialog_look_t look,
                                             mano_widget_id_t confirm_id,
                                             mano_widget_id_t cancel_id);

/// @return True when `confirm_button` or Enter resolved the dialog.
bool mano_form_dialog_confirmed(mano_frame_t *frame, bool confirm_button);

/// @return True when `cancel_button`, Escape or Android Back resolved it.
bool mano_form_dialog_cancelled(mano_frame_t *frame, bool cancel_button);

#endif // MANO_GAME_UI_FORM_H
