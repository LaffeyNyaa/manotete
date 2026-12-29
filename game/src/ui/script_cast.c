#include "manotete/game/ui/script_cast.h"

#include <string.h>

#include "manotete/game/core/game.h"
#include "manotete/game/core/text_list.h"
#include "manotete/game/data/script_types.h"
#include "manotete/game/data/store.h"
#include "manotete/game/ui/script_editor_host.h"

static void
mano_script_cast_note_character(mano_script_character_choice_list_t *choices,
                                const mano_character_t *entry) {
    if (entry == NULL || entry->id == NULL) {
        return;
    }

    for (size_t i = 0; i < choices->count; ++i) {
        if (strcmp(choices->items[i].id, entry->id) == 0) {
            return;
        }
    }

    (void)mano_script_character_choice_list_push(
        choices, entry->id, strlen(entry->id),
        entry->name != NULL ? entry->name : "",
        entry->name != NULL ? strlen(entry->name) : 0);
}

mano_script_character_choice_list_t mano_script_editor_host_character_choices(
    const mano_script_editor_host_t *host) {
    mano_script_character_choice_list_t choices;
    memset(&choices, 0, sizeof(choices));

    if (host == NULL) {
        return choices;
    }

    const mano_game_t *game = mano_script_editor_host_owner(host);

    const mano_script_document_t *script =
        mano_script_editor_host_current_script(host);

    // Snapshot entries lead: the script speaks with the cast it saved before
    // the library's current copy of the same id.
    if (script != NULL) {
        for (size_t i = 0; i < script->snapshot.characters.count; ++i) {
            mano_script_cast_note_character(
                &choices, &script->snapshot.characters.items[i]);
        }
    }

    const mano_character_list_t *library =
        game != NULL
            ? mano_store_characters(mano_game_data((mano_game_t *)game))
            : NULL;

    if (library != NULL) {
        for (size_t i = 0; i < library->count; ++i) {
            mano_script_cast_note_character(&choices, &library->items[i]);
        }
    }

    return choices;
}

static void mano_script_cast_note_expression(mano_text_list_t *names,
                                             const char *name) {
    if (name == NULL) {
        return;
    }

    if (mano_text_list_contains(names, name, strlen(name))) {
        return;
    }

    (void)mano_text_list_push(names, name, strlen(name));
}

mano_text_list_t mano_script_editor_host_expression_choices(
    const mano_script_editor_host_t *host, const char *character_id,
    size_t character_id_size) {
    mano_text_list_t names;
    mano_text_list_init(&names);

    if (host == NULL || character_id == NULL) {
        return names;
    }

    const mano_game_t *game = mano_script_editor_host_owner(host);

    const mano_character_t *resolved = mano_script_editor_host_character_by_id(
        host, character_id, character_id_size);

    if (resolved != NULL) {
        for (size_t i = 0; i < resolved->expressions.count; ++i) {
            mano_script_cast_note_expression(
                &names, resolved->expressions.items[i].name);
        }
    }

    const mano_character_list_t *library =
        game != NULL
            ? mano_store_characters(mano_game_data((mano_game_t *)game))
            : NULL;

    if (library != NULL) {
        for (size_t i = 0; i < library->count; ++i) {
            const mano_character_t *entry = &library->items[i];

            if (entry->id != NULL && strlen(entry->id) == character_id_size &&
                memcmp(entry->id, character_id, character_id_size) == 0) {
                for (size_t j = 0; j < entry->expressions.count; ++j) {
                    mano_script_cast_note_expression(
                        &names, entry->expressions.items[j].name);
                }
            }
        }
    }

    return names;
}
