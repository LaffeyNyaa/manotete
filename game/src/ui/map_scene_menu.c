#include "manotete/game/ui/map_scene_menu.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/button_widget.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/game_types.h"
#include "manotete/game/data/map.h"
#include "manotete/game/data/model_types.h"
#include "manotete/game/data/store.h"

#define TR(key) mano_locale_tr(mano_locale_instance(), key, sizeof(key) - 1U)

bool mano_map_scene_menu_item(const mano_frame_t *frame, mano_widget_id_t id,
                              mano_rect_t area, const char *text,
                              size_t text_size, float opacity) {
    const mano_button_style_t style = {.alpha = opacity};

    return mano_button_widget_button(mano_frame_buttons(frame), id, area, text,
                                     text_size, &style);
}

void mano_map_scene_menu_add_scene(const mano_game_t *game, mano_map_t *target,
                                   mano_map_editor_state_t *editor) {
    const char *name = TR("sceneNew");

    const mano_scene_placement_t placement = {
        .position = {editor->context_world_x,
                     editor->has_floor_y ? editor->floor_y : 0.0F,
                     editor->context_world_z},
        .yaw = 0.0F,
    };

    const int index = mano_map_scene_add(target, name, strlen(name), placement);

    if (index >= 0) {
        (void)mano_store_map_save(mano_game_data(game), target);

        if (!target->has_spawn_scene) {
            target->has_spawn_scene = true;
            target->spawn_scene = index;
            (void)mano_store_map_save(mano_game_data(game), target);
        }
    }

    editor->context_menu_open = false;
}

void mano_map_scene_menu_open_delete(const mano_game_t *game,
                                     mano_map_editor_state_t *editor) {
    if (!editor->has_context_scene_index) {
        return;
    }

    *mano_game_delete_confirm_open(game) = true;
    *mano_game_delete_type(game) = MANO_DELETE_KIND_SCENE;
    *mano_game_delete_index(game) = (size_t)editor->context_scene_index;
    editor->context_menu_open = false;
}
