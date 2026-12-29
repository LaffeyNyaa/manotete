#include "manotete/engine/ui/layout_engine.h"

#include <stdlib.h>

struct mano_layout_engine {
    int scroll_depth;
};

mano_layout_engine_t *mano_layout_engine_create(void) {
    mano_layout_engine_t *engine = malloc(sizeof(mano_layout_engine_t));

    if (engine == NULL) {
        return NULL;
    }

    engine->scroll_depth = 0;
    return engine;
}

void mano_layout_engine_destroy(mano_layout_engine_t *engine) { free(engine); }

void mano_layout_engine_begin_scroll(mano_layout_engine_t *engine,
                                     mano_draw_list_t *target,
                                     mano_rect_t box) {
    mano_draw_list_push_clip(target, box);
    engine->scroll_depth++;
}

void mano_layout_engine_end_scroll(mano_layout_engine_t *engine,
                                   mano_draw_list_t *target) {
    if (engine->scroll_depth > 0) {
        mano_draw_list_pop_clip(target);
        engine->scroll_depth--;
    }
}

void mano_layout_engine_reset_depth(mano_layout_engine_t *engine) {
    engine->scroll_depth = 0;
}

int mano_layout_engine_scroll_depth(const mano_layout_engine_t *engine) {
    return engine->scroll_depth;
}

mano_rect_t mano_layout_engine_panel_box(const mano_frame_metrics_t *metrics,
                                         mano_panel_request_t request) {
    return mano_panel_box(mano_frame_metrics_viewport(metrics), request);
}

mano_rect_t
mano_layout_engine_dropdown_panel_box(const mano_frame_metrics_t *metrics,
                                      mano_rect_t value_box,
                                      size_t option_count, float reveal) {
    return mano_dropdown_panel_box(mano_frame_metrics_viewport(metrics),
                                   value_box, option_count, reveal);
}
