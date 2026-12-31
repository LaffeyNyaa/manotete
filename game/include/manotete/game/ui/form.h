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
#include "manotete/game/ui/form_types.h"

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

/// Draws the row and reports whether a press flipped its value. Compatibility
/// wrapper over `mano_form_check_row`: the whole band toggles and hover/press
/// animate the box, keyed by `look.box_id`; `look.row_id` is unused.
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

/// Draws a dropdown field whose option list lives for the whole frame. The
/// panel queues as a deferred popup, closes on an outside press that it
/// consumes, clamps and flips above the box near the bottom edge, picks only
/// once fully open and keeps its rows clear of the scrollbar gutter.
/// Thin wrapper over `mano_dropdown_field_draw`.
void mano_form_dropdown_field(mano_frame_t *frame, mano_widget_id_t id,
                              mano_rect_t value_box, const char *const *options,
                              size_t count, mano_dropdown_state_t *state,
                              mano_dropdown_pick_fn on_pick, void *user,
                              bool enabled, float opacity);

/// Draws the full dropdown field with a panel input cover, a custom label
/// hook and the full presentation. Thin wrapper over
/// `mano_dropdown_field_draw`.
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

/// Draws the Confirm and Cancel buttons of a dialog footer, confirm first and
/// both sharing `area` with the 8 dp gap between them. A NULL or empty
/// `labels.cancel` draws only the confirm button across the whole footer.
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
