#include "manotete/game/core/controller.h"

#include <stdlib.h>

#include "manotete/engine/core/status.h"

struct mano_controller {
    mano_game_t *runtime;
};

mano_controller_t *mano_controller_create(const mano_game_config_t *source) {
    mano_controller_t *controller = calloc(1U, sizeof(*controller));

    if (controller == NULL) {
        return NULL;
    }

    controller->runtime = mano_game_create();

    if (controller->runtime == NULL ||
        mano_game_configure(controller->runtime, source) != MANO_OK) {
        mano_controller_destroy(controller);
        return NULL;
    }

    return controller;
}

void mano_controller_destroy(mano_controller_t *controller) {
    if (controller == NULL) {
        return;
    }

    mano_game_destroy(controller->runtime);
    free(controller);
}

void mano_controller_handle_event(mano_controller_t *controller,
                                  const SDL_Event *event) {
    if (controller != NULL) {
        mano_game_handle_event(controller->runtime, event);
    }
}

void mano_controller_update(mano_controller_t *controller,
                            const mano_app_frame_t *window) {
    if (controller != NULL) {
        mano_game_update(controller->runtime, window);
    }
}

void mano_controller_draw(mano_controller_t *controller,
                          const mano_app_frame_t *frame) {
    if (controller != NULL) {
        mano_game_draw(controller->runtime, frame);
    }
}

mano_game_t *mano_controller_game(mano_controller_t *controller) {
    return controller == NULL ? NULL : controller->runtime;
}
