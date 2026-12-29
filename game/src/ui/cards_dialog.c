#include "manotete/game/ui/cards_dialog.h"

#include <stddef.h>
#include <stdlib.h>

#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/store.h"

bool mano_cards_dialog_format_delete(const char *key, size_t key_size,
                                     const char *name, char *out,
                                     size_t capacity) {
    if (key == NULL || name == NULL || out == NULL || capacity == 0) {
        return false;
    }

    const char *template_key =
        mano_locale_tr(mano_locale_instance(), key, key_size);

    if (template_key == NULL) {
        return false;
    }

    // The catalog stores printf templates; build the key as a NUL-terminated
    // block before handing it to the printf formatter.
    char *catalog_key = malloc(key_size + 1U);

    if (catalog_key == NULL) {
        return false;
    }

    for (size_t index = 0; index < key_size; ++index) {
        catalog_key[index] = key[index];
    }

    catalog_key[key_size] = '\0';

    mano_text_result_t formatted =
        mano_locale_format(mano_locale_instance(), catalog_key, name);

    free(catalog_key);

    if (formatted.status != MANO_OK || formatted.text == NULL) {
        free(formatted.text);
        return false;
    }

    const size_t length = strlen(formatted.text);
    const bool fit = length < capacity;

    if (fit) {
        memcpy(out, formatted.text, length + 1U);
    } else {
        out[0] = '\0';
    }

    free(formatted.text);
    return fit;
}

bool mano_cards_dialog_delete_confirm_text(const mano_game_t *game, char *out,
                                           size_t capacity) {
    if (game == NULL || out == NULL || capacity == 0) {
        return false;
    }

    const size_t index = *mano_game_delete_index((mano_game_t *)game);
    const mano_delete_kind_t kind = *mano_game_delete_type((mano_game_t *)game);
    const char *name = NULL;
    const char *key = NULL;
    size_t key_size = 0;

    const mano_store_t *store =
        (const mano_store_t *)mano_game_data((mano_game_t *)game);

    switch (kind) {
    case MANO_DELETE_KIND_CHARACTER:
        if (store != NULL) {
            const mano_character_list_t *characters =
                mano_store_characters(store);

            if (characters != NULL && index < characters->count) {
                name = characters->items[index].name;
                key = "dialogDeleteCharacter";
                key_size = 21;
            }
        }

        break;

    case MANO_DELETE_KIND_MAP:
        if (store != NULL) {
            const mano_map_list_t *maps = mano_store_maps(store);

            if (maps != NULL && index < maps->count) {
                name = maps->items[index].name;
                key = "dialogDeleteMap";
                key_size = 15;
            }
        }

        break;

    case MANO_DELETE_KIND_EXPRESSION: {
        const mano_character_t *entry =
            mano_game_current_character((mano_game_t *)game);

        if (entry != NULL && index < entry->expressions.count) {
            name = entry->expressions.items[index].name;
            key = "dialogDeleteExpression";
            key_size = 22;
        }

        break;
    }

    case MANO_DELETE_KIND_SCENE: {
        const mano_map_t *entry = mano_game_current_map((mano_game_t *)game);

        if (entry != NULL && index < entry->scenes.count) {
            name = entry->scenes.items[index].name;
            key = "dialogDeleteScene";
            key_size = 17;
        }

        break;
    }

    case MANO_DELETE_KIND_NONE:
        break;
    }

    if (name == NULL || key == NULL) {
        out[0] = '\0';
        return false;
    }

    return mano_cards_dialog_format_delete(key, key_size, name, out, capacity);
}
