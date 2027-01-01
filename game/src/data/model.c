#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/game/data/character.h"
#include "manotete/game/data/model_types.h"
#include "manotete/game/data/store.h"

bool mano_store_expression_delete(mano_store_t *store,
                                  const mano_character_t *target,
                                  size_t index) {
    if (store == NULL || target == NULL || index >= target->expressions.count) {
        return false;
    }

    const char *sprite = target->expressions.items[index].sprite;

    if (sprite != NULL && sprite[0] != '\0') {
        size_t same = 0U;

        for (size_t other = 0U; other < target->expressions.count; ++other) {
            const char *candidate = target->expressions.items[other].sprite;

            if (candidate != NULL && strcmp(candidate, sprite) == 0) {
                ++same;
            }
        }

        if (same < 2U) {
            const mano_text_result_t path =
                mano_store_path(store, sprite, strlen(sprite));

            if (path.status == MANO_OK && path.text != NULL) {
                (void)mano_file_io_remove(path.text, strlen(path.text));
                free(path.text);
            }
        }
    }

    return mano_character_expression_remove(target, index);
}
