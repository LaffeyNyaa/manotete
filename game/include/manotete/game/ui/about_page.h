#ifndef MANO_GAME_UI_ABOUT_PAGE_H
#define MANO_GAME_UI_ABOUT_PAGE_H

#include <stddef.h>

#include "manotete/engine/ui/rect.h"

typedef struct mano_frame mano_frame_t;
typedef struct mano_about_state mano_about_state_t;

/// The name and license identifier of the open document, both elided at their
/// own ends when the pane is narrow; a document that is not a license carries
/// no identifier.
typedef struct mano_about_document_header_text {
    const char *name;
    size_t name_size;
    const char *spdx;
    size_t spdx_size;
} mano_about_document_header_text_t;

/// Draws the license rows and the version readout below them.
void mano_about_page_draw_license_list(const mano_frame_t *frame,
                                       mano_about_state_t *state,
                                       mano_rect_t area, const char *version,
                                       size_t version_size);

/// Draws the selected document and routes the fade between two documents.
void mano_about_page_draw_document(const mano_frame_t *frame,
                                   const mano_about_state_t *state,
                                   mano_rect_t area);

#endif // MANO_GAME_UI_ABOUT_PAGE_H
