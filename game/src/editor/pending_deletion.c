#include "manotete/game/editor/pending_deletion.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/game_types.h"
#include "manotete/game/data/character.h"
#include "manotete/game/data/list.h"
#include "manotete/game/data/map.h"
#include "manotete/game/data/store.h"
#include "manotete/game/data/text.h"

static void mano_editor_drop_texture(const mano_game_t *owner,
                                     const char *relative) {
    if (relative != NULL && relative[0] != '\0') {
        mano_game_forget_texture(owner, relative);
    }
}

static void mano_editor_forget_floor(const mano_map_floor_memory_t *memory,
                                     const char *map_id) {
    for (size_t index = 0U; index < memory->count; ++index) {
        if (mano_text_equals(memory->items[index].map_id, map_id,
                             strlen(map_id))) {
            free(memory->items[index].map_id);

            mano_list_remove_at(memory->items, &memory->count, index,
                                sizeof(mano_map_floor_memory_entry_t));

            return;
        }
    }
}

static void mano_editor_delete_character(const mano_game_t *owner) {
    const size_t index = *mano_game_delete_index(owner);
    mano_store_t *store = mano_game_data(owner);
    const mano_character_list_t *characters = mano_store_characters(store);

    if (index >= characters->count) {
        return;
    }

    for (size_t item = 0; item < characters->items[index].expressions.count;
         ++item) {
        mano_editor_drop_texture(
            owner, characters->items[index].expressions.items[item].sprite);
    }

    (void)mano_store_character_delete(store, index);
    mano_game_character_editor(owner)->character_index = 0U;
}

static void mano_editor_delete_map(const mano_game_t *owner) {
    const size_t index = *mano_game_delete_index(owner);
    mano_store_t *store = mano_game_data(owner);
    const mano_map_list_t *maps = mano_store_maps(store);

    if (index >= maps->count) {
        return;
    }

    const mano_map_t *map_data = &maps->items[index];
    mano_editor_drop_texture(owner, map_data->thumbnail);

    for (size_t item = 0; item < map_data->scenes.count; ++item) {
        mano_editor_drop_texture(owner, map_data->scenes.items[item].image);
    }

    mano_editor_forget_floor(&mano_game_map_editor(owner)->floor_memory,
                             map_data->id);

    (void)mano_store_map_delete(store, index);
    mano_game_map_editor(owner)->map_index = 0U;
}

static void mano_editor_delete_expression(const mano_game_t *owner) {
    const size_t index = *mano_game_delete_index(owner);
    mano_store_t *store = mano_game_data(owner);
    mano_character_t *character = mano_game_current_character(owner);

    if (character == NULL || index >= character->expressions.count) {
        return;
    }

    mano_editor_drop_texture(owner, character->expressions.items[index].sprite);
    (void)mano_store_expression_delete(store, character, index);
    (void)mano_store_character_save(store, character);
}

static void mano_editor_delete_scene(const mano_game_t *owner) {
    const size_t index = *mano_game_delete_index(owner);
    mano_store_t *store = mano_game_data(owner);
    mano_map_editor_state_t *editor = mano_game_map_editor(owner);
    mano_map_t *map_data = mano_game_current_map(owner);

    if (map_data == NULL || index >= map_data->scenes.count) {
        return;
    }

    const char *image = map_data->scenes.items[index].image;
    size_t same_image = 0U;

    for (size_t item = 0; item < map_data->scenes.count; ++item) {
        if (mano_text_same(map_data->scenes.items[item].image, image)) {
            ++same_image;
        }
    }

    const bool referenced = same_image > 1U;

    const bool removed = mano_store_map_scene_remove(
        store, (mano_map_scene_ref_t){editor->map_index, index});

    if (!removed) {
        return;
    }

    mano_editor_drop_texture(owner, image);

    if (image != NULL && image[0] != '\0' && !referenced) {
        const mano_text_result_t path =
            mano_store_path(store, image, strlen(image));

        if (path.status == MANO_OK && path.text != NULL) {
            (void)mano_file_io_remove(path.text, strlen(path.text));
            free(path.text);
        }
    }

    if (index < editor->scene_index) {
        --editor->scene_index;
    }

    if (editor->scene_index >= map_data->scenes.count) {
        editor->scene_index = 0U;
    }

    editor->has_context_scene_index = false;
}

void mano_pending_deletion_run(const mano_game_t *owner) {
    if (owner == NULL) {
        return;
    }

    switch (*mano_game_delete_type(owner)) {
    case MANO_DELETE_KIND_CHARACTER:
        mano_editor_delete_character(owner);
        break;
    case MANO_DELETE_KIND_MAP:
        mano_editor_delete_map(owner);
        break;
    case MANO_DELETE_KIND_EXPRESSION:
        mano_editor_delete_expression(owner);
        break;
    case MANO_DELETE_KIND_SCENE:
        mano_editor_delete_scene(owner);
        break;
    case MANO_DELETE_KIND_NONE:
        break;
    }
}
