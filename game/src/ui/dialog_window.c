#include "manotete/game/ui/dialog_window.h"

#include <stdlib.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/modal_scope.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/ui/form.h"

struct mano_dialog_window {
    float alpha;
    bool ready;
    mano_modal_scope_t *scope;
    mano_rect_t content;
};

mano_dialog_window_t *mano_dialog_window_create(const mano_frame_t *frame,
                                                mano_dialog_shape_t shape,
                                                const char *title,
                                                size_t title_size,
                                                float opacity, bool ready) {
    if (frame == NULL) {
        return NULL;
    }

    mano_dialog_window_t *window = calloc(1, sizeof(*window));

    if (window == NULL) {
        return NULL;
    }

    window->alpha = mano_modal_alpha(opacity);
    window->ready = ready;
    window->scope = mano_modal_scope_create(frame, window->alpha, !ready);

    const mano_rect_t viewport =
        mano_surface_painter_viewport(mano_frame_surfaces(frame));

    const mano_panel_request_t request = {
        .width = shape.width,
        .height = shape.height,
        .margin = shape.margin > 0.0F ? shape.margin : MANO_MODAL_MARGIN,
    };

    const mano_rect_t box = mano_panel_box(viewport, request);

    window->content =
        mano_form_dialog_panel(frame, box, title, title_size, window->alpha);

    return window;
}

void mano_dialog_window_destroy(mano_dialog_window_t *window) {
    if (window == NULL) {
        return;
    }

    mano_modal_scope_destroy(window->scope);
    free(window);
}

float mano_dialog_window_alpha(const mano_dialog_window_t *window) {
    return window != NULL ? window->alpha : 0.0F;
}

bool mano_dialog_window_ready(const mano_dialog_window_t *window) {
    return window != NULL && window->ready;
}

mano_rect_t mano_dialog_window_content(const mano_dialog_window_t *window) {
    return window != NULL ? window->content : (mano_rect_t){0};
}

mano_rect_t mano_dialog_window_footer_box(const mano_dialog_window_t *window) {
    const mano_rect_t area =
        window != NULL ? window->content : (mano_rect_t){0};

    return (mano_rect_t){
        .x = area.x,
        .y = mano_rect_bottom(area) - MANO_THEME_MODAL_FOOTER_HEIGHT,
        .w = area.w,
        .h = MANO_THEME_MODAL_FOOTER_HEIGHT,
    };
}
