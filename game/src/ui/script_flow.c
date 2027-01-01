#include "manotete/game/ui/script_flow.h"

#include <stdlib.h>

#include "manotete/game/core/game.h"
#include "manotete/game/core/screen_router.h"
#include "manotete/game/core/text_list.h"
#include "manotete/game/ui/script_assets.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/script_modal.h"
#include "manotete/game/ui/script_work_host.h"

void mano_script_enter_list(const mano_game_t *game) {
    if (mano_game_script_view(game) == NULL) {
        mano_script_state_t *view = calloc(1U, sizeof(*view));

        if (view == NULL) {
            return;
        }

        mano_script_state_reset(view);
        mano_game_set_script_view(game, view);
    }

    mano_game_set_screen(game, MANO_SCREEN_SCRIPT_LIST);
}

void mano_script_enter_edit(const mano_game_t *game, size_t index) {
    mano_game_script_editor(game)->script_index = index;

    mano_script_state_t *view = mano_game_script_view(game);

    if (view == NULL) {
        view = calloc(1U, sizeof(*view));

        if (view == NULL) {
            return;
        }

        mano_game_set_script_view(game, view);
    }

    mano_script_state_reset(view);
    mano_game_set_screen(game, MANO_SCREEN_SCRIPT_EDIT);

    // The editor stays black until its first scene is in VRAM; the cache
    // decodes the images on its own threads while the screen fades out.
    mano_text_list_t *transition =
        mano_screen_router_transition_assets(mano_game_screens(game));

    mano_text_list_destroy(transition);

    *transition =
        mano_script_editor_host_scene_paths(mano_game_script_ui(game), 0);

    mano_script_prefetch(game, transition);
}

bool mano_script_escape(const mano_game_t *game) {
    if (mano_game_current_screen(game) == MANO_SCREEN_SCRIPT_EDIT) {
        mano_script_state_t *state = mano_game_script_view(game);

        if (state == NULL) {
            mano_game_set_screen(game, MANO_SCREEN_SCRIPT_LIST);
            return true;
        }

        if (mano_script_state_preview_active(state)) {
            mano_script_editor_host_end_preview(mano_game_script_ui(game));
            return true;
        }

        if (mano_script_close_dialogs(state)) {
            return true;
        }

        mano_script_editor_host_save_script(mano_game_script_ui(game));
        mano_script_work_host_cancel(mano_game_script_work_ui(game));
        mano_game_set_screen(game, MANO_SCREEN_SCRIPT_LIST);
        return true;
    }

    if (mano_game_current_screen(game) == MANO_SCREEN_SCRIPT_LIST) {
        mano_script_state_t *state = mano_game_script_view(game);

        if (state != NULL && mano_script_close_dialogs(state)) {
            return true;
        }

        mano_game_set_screen(game, MANO_SCREEN_MENU);
        return true;
    }

    return false;
}
