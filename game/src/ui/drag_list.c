#include "manotete/game/ui/drag_list.h"

bool mano_drag_list_active(const mano_reorder_list_view_t *view) {
    return mano_reorder_list_active(view);
}

size_t mano_drag_list_dragged(const mano_reorder_list_view_t *view) {
    return mano_reorder_list_dragged(view);
}

mano_rect_t mano_drag_list_box(const mano_reorder_list_view_t *view,
                               mano_rect_t size, mano_point_t at) {
    return mano_reorder_list_box(view, size, at);
}

size_t mano_drag_list_slot(const mano_reorder_list_view_t *view, size_t index) {
    return mano_reorder_list_slot(view, index);
}

void mano_drag_list_begin(const mano_reorder_list_view_t *view, size_t index,
                          mano_point_t at, mano_rect_t slot) {
    mano_reorder_list_begin(view, index, at, slot);
}

void mano_drag_list_begin_touch(const mano_reorder_list_view_t *view,
                                size_t index, mano_rect_t slot) {
    mano_reorder_list_begin_touch(view, index, slot);
}

void mano_drag_list_hover(const mano_reorder_list_view_t *view, size_t slot) {
    mano_reorder_list_hover(view, slot);
}

void mano_drag_list_animate(const mano_reorder_list_view_t *view, float delta,
                            const mano_rect_t *cells, size_t count) {
    mano_reorder_list_animate(view, delta, cells, count);
}

bool mano_drag_list_end(const mano_reorder_list_view_t *view,
                        const size_t *clicked) {
    return mano_reorder_list_end(view, clicked);
}
