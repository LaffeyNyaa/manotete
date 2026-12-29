#ifndef MANO_GAME_UI_ROLE_MODAL_PAGE_H
#define MANO_GAME_UI_ROLE_MODAL_PAGE_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/game/core/lobby_form_types.h"
#include "manotete/game/data/store_types.h"
#include "manotete/game/ui/fade.h"

#define MANO_ROLE_PANEL_WIDTH 560.0F
#define MANO_ROLE_ADD_WIDTH 460.0F
#define MANO_ROLE_HEADER_HEIGHT 36.0F
#define MANO_ROLE_ROW_HEIGHT 32.0F
#define MANO_ROLE_ROW_PITCH 40.0F
#define MANO_ROLE_EMPTY_HEIGHT 29.0F
#define MANO_ROLE_ACTION_WIDTH 76.0F
#define MANO_ROLE_DROP_WIDTH 32.0F
#define MANO_ROLE_DROP_HEIGHT 26.0F
#define MANO_ROLE_FOOTER_GAP 16.0F
#define MANO_ROLE_FIRST_GAP 8.0F

/// The state of the role-list modal and the nested add-role dialog.
typedef struct mano_role_modal_state {
    bool role_list_open;
    bool role_list_cancelled;
    mano_fade_t role_list_modal;
    bool role_add_open;
    bool role_add_dropdown_open;
    int role_add_index;
    mano_fade_t role_add_modal;
} mano_role_modal_state_t;

/// Initializes a closed role modal state with the shared fade speeds.
void mano_role_modal_state_init(mano_role_modal_state_t *state);

/// Shared column metrics one role row draws against.
typedef struct mano_role_row_layout {
    float name_width;
    float rows_top;
    float width;
    float opacity;
} mano_role_row_layout_t;

/// @return Indices of library characters not yet listed in `lobby`.
/// @param out Caller array receiving the indices.
/// @param capacity Maximum number of indices to write.
/// @return Number of candidates found, up to `capacity`.
size_t mano_role_modal_page_candidates(const mano_lobby_state_t *lobby,
                                       const mano_character_t *characters,
                                       size_t character_count, size_t *out,
                                       size_t capacity);

/// Restores the prepared snapshot when the list was cancelled and closes both
/// role dialogs.
void mano_role_modal_page_release_list_modal(mano_lobby_state_t *lobby,
                                             mano_role_modal_state_t *state);

/// Begins fading the add dialog out, keeping its state until the fade ends.
void mano_role_modal_page_begin_close_add(mano_role_modal_state_t *state);

/// Drops the add dialog and resets its choice.
void mano_role_modal_page_release_add(mano_role_modal_state_t *state);

/// Opens the add-role dialog fresh on the first candidate.
void mano_role_modal_page_open_add(mano_role_modal_state_t *state);

/// Draws one row of the role list: its character name in the role's color, the
/// Unique checkbox and the delete cross.
/// @return True when the row's delete button was pressed.
bool mano_role_modal_page_draw_row(mano_frame_t *frame,
                                   mano_lobby_state_t *lobby,
                                   const mano_character_list_t *characters,
                                   const mano_role_row_layout_t *layout,
                                   size_t index);

/// Draws the column captions and the Add button above the scrolling rows.
void mano_role_modal_page_draw_header(mano_frame_t *frame,
                                      mano_lobby_state_t *lobby,
                                      mano_role_modal_state_t *state,
                                      const mano_character_list_t *characters,
                                      mano_rect_t content, float header_top,
                                      float name_width, float opacity);

/// Draws the centered add-role dialog and stores the choice it ends on.
void mano_role_modal_page_draw_add_popup(
    mano_frame_t *frame, mano_lobby_state_t *lobby,
    mano_role_modal_state_t *state, const mano_character_list_t *characters,
    float opacity, bool ready);

/// Removes the role at `index` from the prepared list.
void mano_role_modal_page_remove_role(mano_lobby_state_t *lobby, size_t index);

#endif // MANO_GAME_UI_ROLE_MODAL_PAGE_H
