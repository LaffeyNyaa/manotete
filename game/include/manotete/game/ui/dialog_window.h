#ifndef MANO_GAME_UI_DIALOG_WINDOW_H
#define MANO_GAME_UI_DIALOG_WINDOW_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/rect.h"
#include "manotete/game/ui/modal_metrics.h"

typedef struct mano_frame mano_frame_t;

/// Size and edge clamp a centered modal panel asks for.
typedef struct mano_dialog_shape {
    float width;
    float height;
    float margin;
} mano_dialog_shape_t;

/// The centered modal frame every dialog repeats: dimmed backdrop, shared
/// modal input scope under the caller's ready gate, clamped panel and title.
typedef struct mano_dialog_window mano_dialog_window_t;

/// Opens a dialog shell over `frame`. `opacity` is the dialog's live fade
/// value; `ready` is the caller's own gate for whether the dialog may take
/// input this frame. Release with `mano_dialog_window_destroy`.
/// @return The dialog shell, or NULL on allocation failure.
mano_dialog_window_t *mano_dialog_window_create(const mano_frame_t *frame,
                                                mano_dialog_shape_t shape,
                                                const char *title,
                                                size_t title_size,
                                                float opacity, bool ready);

/// Closes the dialog's input scope and releases `window`; NULL is a no-op.
void mano_dialog_window_destroy(mano_dialog_window_t *window);

/// @return The clamped alpha the panel and its widgets paint with.
float mano_dialog_window_alpha(const mano_dialog_window_t *window);

/// @return Whether the dialog is fully revealed and clear to react.
bool mano_dialog_window_ready(const mano_dialog_window_t *window);

/// @return The area inside the panel below its title where the body lays out.
mano_rect_t mano_dialog_window_content(const mano_dialog_window_t *window);

/// @return The footer band pinned to the panel's bottom edge.
mano_rect_t mano_dialog_window_footer_box(const mano_dialog_window_t *window);

#endif // MANO_GAME_UI_DIALOG_WINDOW_H
