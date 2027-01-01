#include "manotete/game/net/library_character.h"

#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/core/game.h"
#include "manotete/game/net/net_collections.h"

mano_status_t mano_library_character(const void *game, const char *id,
                                     size_t id_size,
                                     const mano_character_t **out) {
    if (out != NULL) {
        *out = NULL;
    }

    if (game == NULL || id == NULL || id_size == 0U || out == NULL) {
        return MANO_ERR_INVALID;
    }

    const mano_character_t *current =
        mano_game_current_character((mano_game_t *)game);

    if (current == NULL || current->id == NULL ||
        strlen(current->id) != id_size ||
        memcmp(current->id, id, id_size) != 0) {
        return MANO_ERR_INVALID;
    }

    *out = current;
    return MANO_OK;
}

mano_text_result_t
mano_character_preview(const void *game,
                       const mano_character_t *character_data) {
    (void)game;

    if (character_data == NULL || character_data->expressions.count == 0U ||
        character_data->expressions.items[0].sprite == NULL) {
        return (mano_text_result_t){MANO_OK, mano_net_str_dup("", 0U)};
    }

    const char *sprite = character_data->expressions.items[0].sprite;

    return (mano_text_result_t){MANO_OK,
                                mano_net_str_dup(sprite, strlen(sprite))};
}
