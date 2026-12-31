#include "manotete/game/core/screen_router.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>

#include "manotete/engine/core/anim.h"
#include "manotete/game/core/text_list.h"

enum { MANO_SCREEN_TRANSITION_SPEED = 4 };

struct mano_screen_router {
    const mano_game_hooks_t *hooks;
    mano_screen_t current_screen;
    mano_screen_t pending_screen;
    float transition_alpha;
    float menu_cover;
    bool transition_pending;
    bool transition_library_hold;
    bool assets_release_pending;
    mano_text_list_t transition_assets;
};

static bool screen_has_session(mano_screen_t target) {
    return target == MANO_SCREEN_JOIN_GAME ||
           target == MANO_SCREEN_ROLE_SELECT || target == MANO_SCREEN_LOADING ||
           target == MANO_SCREEN_PLAY_STATE;
}

static bool is_map_editor_screen(mano_screen_t target) {
    return target == MANO_SCREEN_MAP_EDIT || target == MANO_SCREEN_SCENE_EDIT;
}

static void release_transition_assets(mano_screen_router_t *router,
                                      mano_screen_t from, mano_screen_t to) {
    if (router->hooks->release_screen_assets == NULL ||
        (is_map_editor_screen(from) && is_map_editor_screen(to))) {
        return;
    }

    router->hooks->release_screen_assets(router->hooks->user, from);

    if (is_map_editor_screen(from)) {
        router->hooks->release_screen_assets(router->hooks->user,
                                             from == MANO_SCREEN_MAP_EDIT
                                                 ? MANO_SCREEN_SCENE_EDIT
                                                 : MANO_SCREEN_MAP_EDIT);
    }
}

static void commit_screen_switch(mano_screen_router_t *router) {
    const mano_screen_t from = router->current_screen;
    const mano_screen_t to = router->pending_screen;

    release_transition_assets(router, from, to);
    router->current_screen = to;
    router->transition_pending = false;

    if (router->hooks->clear_departed_dialogs != NULL) {
        router->hooks->clear_departed_dialogs(router->hooks->user);
    }

    if (router->hooks->on_screen_leave != NULL) {
        router->hooks->on_screen_leave(router->hooks->user, from, to);
    }

    if (screen_has_session(from) && !screen_has_session(to) &&
        router->hooks->on_session_leave != NULL) {
        router->hooks->on_session_leave(router->hooks->user, from, to);
    }

    // The menu backdrop keeps its textures in the shared cache while it runs;
    // the loading, play, replay and script screens own the stage instead.
    if ((to == MANO_SCREEN_LOADING || to == MANO_SCREEN_PLAY_STATE ||
         to == MANO_SCREEN_REPLAY || to == MANO_SCREEN_SCRIPT_EDIT) &&
        router->hooks->stop_menu_background != NULL) {
        router->hooks->stop_menu_background(router->hooks->user);
    }

    if (to == MANO_SCREEN_PLAY_STATE) {
        if (router->hooks->begin_session_recording != NULL) {
            router->hooks->begin_session_recording(router->hooks->user);
        }
    } else if (from == MANO_SCREEN_PLAY_STATE) {
        if (router->hooks->end_session_recording != NULL) {
            router->hooks->end_session_recording(router->hooks->user);
        }
    }

    if (to == MANO_SCREEN_MENU &&
        router->hooks->refresh_menu_background != NULL) {
        router->hooks->refresh_menu_background(router->hooks->user);
    }

    if (router->hooks->on_screen_enter != NULL) {
        router->hooks->on_screen_enter(router->hooks->user, to, from);
    }

    router->transition_library_hold = to == MANO_SCREEN_RECORDING_MANAGER;
}

static void fade_transition_in(mano_screen_router_t *router, float delta) {
    if (router->transition_alpha <= 0.0F) {
        return;
    }

    if (router->transition_assets.count > 0U) {
        if (router->hooks->screen_paths_ready == NULL ||
            !router->hooks->screen_paths_ready(router->hooks->user,
                                               &router->transition_assets)) {
            return;
        }

        mano_text_list_clear(&router->transition_assets);
    }

    if (router->transition_library_hold) {
        if (router->hooks->library_busy != NULL &&
            router->hooks->library_busy(router->hooks->user)) {
            return;
        }

        router->transition_library_hold = false;
    }

    const mano_anim_glide_t goal = {0.0F, (float)MANO_SCREEN_TRANSITION_SPEED};

    router->transition_alpha =
        mano_anim_approach(router->transition_alpha, goal, delta);
}

mano_screen_router_t *
mano_screen_router_create(const mano_game_hooks_t *hooks) {
    if (hooks == NULL) {
        return NULL;
    }

    mano_screen_router_t *router = calloc(1U, sizeof(*router));

    if (router == NULL) {
        return NULL;
    }

    router->hooks = hooks;
    router->current_screen = MANO_SCREEN_MENU;
    router->pending_screen = MANO_SCREEN_MENU;
    router->transition_alpha = 1.0F;
    mano_text_list_init(&router->transition_assets);
    return router;
}

void mano_screen_router_destroy(mano_screen_router_t *router) {
    if (router == NULL) {
        return;
    }

    mano_text_list_destroy(&router->transition_assets);
    free(router);
}

void mano_screen_router_set_screen(mano_screen_router_t *router,
                                   mano_screen_t target) {
    if (router == NULL || target == router->current_screen) {
        return;
    }

    mano_text_list_clear(&router->transition_assets);
    router->pending_screen = target;
    router->transition_pending = true;
}

void mano_screen_router_dispatch(mano_screen_router_t *router) {
    if (router != NULL && router->hooks->draw_screen != NULL) {
        router->hooks->draw_screen(router->hooks->user, router->current_screen);
    }
}

void mano_screen_router_update_transition(mano_screen_router_t *router,
                                          float delta) {
    if (router == NULL) {
        return;
    }

    if (!router->transition_pending) {
        fade_transition_in(router, delta);
        return;
    }

    const mano_anim_glide_t goal = {1.0F, (float)MANO_SCREEN_TRANSITION_SPEED};

    router->transition_alpha =
        mano_anim_approach(router->transition_alpha, goal, delta);

    if (router->transition_alpha >= 1.0F) {
        commit_screen_switch(router);
    }
}

void mano_screen_router_release_pending_assets(mano_screen_router_t *router) {
    if (router == NULL || !router->assets_release_pending) {
        return;
    }

    const bool covered = router->transition_alpha >= 1.0F;

    const bool settled =
        !router->transition_pending && router->transition_alpha <= 0.0F;

    if (!covered && !settled) {
        return;
    }

    router->assets_release_pending = false;

    if (router->hooks->clear_assets != NULL) {
        router->hooks->clear_assets(router->hooks->user);
    }
}

void mano_screen_router_set_assets_release_pending(mano_screen_router_t *router,
                                                   bool value) {
    if (router != NULL) {
        router->assets_release_pending = value;
    }
}

void mano_screen_router_set_transition_library_hold(
    mano_screen_router_t *router, bool value) {
    if (router != NULL) {
        router->transition_library_hold = value;
    }
}

void mano_screen_router_set_cover(mano_screen_router_t *router, float value) {
    if (router != NULL) {
        router->menu_cover = value;
    }
}

void mano_screen_router_approach_cover(mano_screen_router_t *router,
                                       float target, float speed, float delta) {
    if (router == NULL) {
        return;
    }

    const mano_anim_glide_t goal = {target, speed};
    router->menu_cover = mano_anim_approach(router->menu_cover, goal, delta);
}

mano_screen_t
mano_screen_router_current_screen(const mano_screen_router_t *router) {
    return router != NULL ? router->current_screen : MANO_SCREEN_MENU;
}

mano_screen_t
mano_screen_router_pending_screen(const mano_screen_router_t *router) {
    return router != NULL ? router->pending_screen : MANO_SCREEN_MENU;
}

float mano_screen_router_transition_alpha(const mano_screen_router_t *router) {
    return router != NULL ? router->transition_alpha : 0.0F;
}

bool mano_screen_router_transition_pending(const mano_screen_router_t *router) {
    return router != NULL && router->transition_pending;
}

bool mano_screen_router_assets_release_pending(
    const mano_screen_router_t *router) {
    return router != NULL && router->assets_release_pending;
}

bool mano_screen_router_transition_library_hold(
    const mano_screen_router_t *router) {
    return router != NULL && router->transition_library_hold;
}

float mano_screen_router_menu_cover(const mano_screen_router_t *router) {
    return router != NULL ? router->menu_cover : 0.0F;
}

mano_text_list_t *
mano_screen_router_transition_assets(mano_screen_router_t *router) {
    return router != NULL ? &router->transition_assets : NULL;
}

const mano_text_list_t *
mano_screen_router_transition_assets_const(const mano_screen_router_t *router) {
    return router != NULL ? &router->transition_assets : NULL;
}

void mano_screen_router_clear_transition_assets(mano_screen_router_t *router) {
    if (router != NULL) {
        mano_text_list_clear(&router->transition_assets);
    }
}
