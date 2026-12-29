#include "manotete/game/play/room_view.h"

#include <stdlib.h>

#include "manotete/game/play/room.h"

struct mano_play_room_view {
    mano_play_room_t data;
};

mano_play_room_view_t *mano_play_room_view_create(void) {
    mano_play_room_view_t *view = calloc(1U, sizeof(*view));

    if (view == NULL) {
        return NULL;
    }

    mano_play_room_init(&view->data);
    return view;
}

void mano_play_room_view_destroy(mano_play_room_view_t *view) {
    if (view == NULL) {
        return;
    }

    mano_play_room_destroy(&view->data);
    free(view);
}

mano_play_room_t *mano_play_room_view_data(mano_play_room_view_t *view) {
    return view != NULL ? &view->data : NULL;
}

const mano_play_room_t *
mano_play_room_view_data_const(const mano_play_room_view_t *view) {
    return view != NULL ? &view->data : NULL;
}

mano_play_player_t *
mano_play_room_view_player_by_id(mano_play_room_view_t *view, uint32_t id) {
    return view != NULL ? mano_play_room_player_by_id(&view->data, id) : NULL;
}

const mano_play_player_t *
mano_play_room_view_player_by_id_const(const mano_play_room_view_t *view,
                                       uint32_t id) {
    return view != NULL ? mano_play_room_player_by_id_const(&view->data, id)
                        : NULL;
}

mano_play_player_t *mano_play_room_view_self(mano_play_room_view_t *view) {
    return view != NULL ? mano_play_room_self(&view->data) : NULL;
}

const mano_play_player_t *
mano_play_room_view_self_const(const mano_play_room_view_t *view) {
    return view != NULL ? mano_play_room_self_const(&view->data) : NULL;
}

bool mano_play_room_view_current_scene(const mano_play_room_view_t *view,
                                       int32_t *out_scene) {
    return view != NULL ? mano_play_room_current_scene(&view->data, out_scene)
                        : false;
}

uint32_t mano_play_room_view_people_count(const mano_play_room_view_t *view) {
    return view != NULL ? mano_play_room_people_count(&view->data) : 0U;
}

mano_text_result_t
mano_play_room_view_scene_image(const mano_play_room_view_t *view,
                                bool has_scene, int scene_index) {
    if (view == NULL) {
        return (mano_text_result_t){MANO_ERR_INVALID, NULL};
    }

    return mano_play_room_scene_image(&view->data, has_scene, scene_index);
}

size_t mano_play_room_view_group_size(const mano_play_room_view_t *view,
                                      uint32_t key) {
    return view != NULL ? mano_play_room_group_size(&view->data, key) : 0U;
}

uint32_t
mano_play_room_view_cooldown_remaining(const mano_play_room_view_t *view,
                                       uint64_t now_ms) {
    return view != NULL ? mano_play_room_cooldown_remaining(&view->data, now_ms)
                        : 0U;
}
