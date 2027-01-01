#include "manotete/game/ui/script_edit_document.h"

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/text_list.h"
#include "manotete/game/data/script.h"
#include "manotete/game/data/store.h"
#include "manotete/game/data/text.h"
#include "manotete/game/ui/script_cast.h"
#include "manotete/game/ui/script_edit_panel_sync.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/script_modal.h"

static void mano_script_edit_destroy_line(const mano_script_line_t *item) {
    mano_text_release(&item->text);
    mano_text_release(&item->speaker);
    mano_text_release(&item->spoken_text);
    mano_text_release(&item->voice);
    mano_text_release(&item->music_id);

    for (size_t i = 0; i < item->actors.count; ++i) {
        free(item->actors.items[i].character_id);
        free(item->actors.items[i].expression);
    }

    free(item->actors.items);
    memset(item, 0, sizeof(*item));
}

static void
mano_script_edit_destroy_scene(const mano_script_scene_entry_t *item) {
    mano_text_release(&item->name);

    for (size_t i = 0; i < item->lines.count; ++i) {
        mano_script_edit_destroy_line(item->lines.items + i);
    }

    free(item->lines.items);
    memset(item, 0, sizeof(*item));
}

mano_script_document_t *
mano_script_editor_host_current_script(const mano_script_editor_host_t *host) {
    mano_game_t *game = mano_script_editor_host_owner(host);
    const size_t index = mano_game_script_editor(game)->script_index;

    const mano_script_list_t *scripts =
        mano_store_scripts(mano_game_data(game));

    if (scripts == NULL || index >= scripts->count) {
        return NULL;
    }

    return mano_store_script_at(mano_game_data(game), index);
}

const mano_map_t *
mano_script_editor_host_bound_map(const mano_script_editor_host_t *host) {
    mano_game_t *game = mano_script_editor_host_owner(host);

    const mano_script_document_t *script =
        mano_script_editor_host_current_script(host);

    if (script == NULL) {
        return NULL;
    }

    const mano_store_t *store = mano_game_data(game);

    // The captured map leads while it still names the binding, so a device
    // without the map draws the script from the snapshot; a freshly rebound
    // script reads the new library map until its next save recaptures.
    if (script->snapshot.has_bound_map) {
        const mano_map_t *captured = &script->snapshot.bound_map;

        if (strcmp(captured->id, script->map_id) == 0) {
            return captured;
        }

        const mano_map_list_t *maps = mano_store_maps(store);

        for (size_t i = 0; i < maps->count; ++i) {
            if (strcmp(maps->items[i].id, script->map_id) == 0) {
                return &maps->items[i];
            }
        }

        return captured;
    }

    const mano_map_list_t *maps = mano_store_maps(store);

    for (size_t i = 0; i < maps->count; ++i) {
        if (strcmp(maps->items[i].id, script->map_id) == 0) {
            return &maps->items[i];
        }
    }

    return NULL;
}

mano_script_scene_entry_t *
mano_script_editor_host_selected_scene(const mano_script_editor_host_t *host) {
    mano_game_t *game = mano_script_editor_host_owner(host);
    const mano_script_state_t *state = mano_game_script_view(game);

    mano_script_document_t *script =
        mano_script_editor_host_current_script(host);

    if (state == NULL || script == NULL ||
        mano_script_state_scene_index(state) >= script->scenes.count) {
        return NULL;
    }

    return &script->scenes.items[mano_script_state_scene_index(state)];
}

mano_script_line_t *
mano_script_editor_host_selected_line(const mano_script_editor_host_t *host) {
    mano_game_t *game = mano_script_editor_host_owner(host);

    mano_script_scene_entry_t *scene =
        mano_script_editor_host_selected_scene(host);

    const mano_script_state_t *state = mano_game_script_view(game);

    if (scene == NULL || state == NULL ||
        mano_script_state_line_index(state) >= scene->lines.count) {
        return NULL;
    }

    return &scene->lines.items[mano_script_state_line_index(state)];
}

const mano_character_t *
mano_script_editor_host_character_by_id(const mano_script_editor_host_t *host,
                                        const char *id, size_t id_size) {
    if (host == NULL || id == NULL) {
        return NULL;
    }

    mano_game_t *game = mano_script_editor_host_owner(host);

    // The snapshot entry wins: a device without the character still speaks
    // with the captured name, colour and sprites, and a library edit does not
    // rewrite what the script saved.
    const mano_script_document_t *script =
        mano_script_editor_host_current_script(host);

    if (script != NULL) {
        const mano_character_list_t *captured = &script->snapshot.characters;

        for (size_t i = 0; i < captured->count; ++i) {
            if (captured->items[i].id != NULL &&
                strlen(captured->items[i].id) == id_size &&
                memcmp(captured->items[i].id, id, id_size) == 0) {
                return &captured->items[i];
            }
        }
    }

    const mano_character_list_t *characters =
        mano_store_characters(mano_game_data(game));

    for (size_t i = 0; i < characters->count; ++i) {
        if (characters->items[i].id != NULL &&
            strlen(characters->items[i].id) == id_size &&
            memcmp(characters->items[i].id, id, id_size) == 0) {
            return &characters->items[i];
        }
    }

    return NULL;
}

void mano_script_editor_host_save_script(
    const mano_script_editor_host_t *host) {
    mano_game_t *game = mano_script_editor_host_owner(host);

    mano_script_document_t *script =
        mano_script_editor_host_current_script(host);

    if (script == NULL) {
        return;
    }

    if (!mano_store_script_save_document(mano_game_data(game), script)) {
        mano_script_state_t *state = mano_game_script_view(game);

        if (state != NULL) {
            mano_script_state_set_saved_hold(state, 0.0F);
        }

        const mano_locale_t *locale = mano_locale_instance();
        const char *title = mano_locale_tr(locale, "scriptEditorTitle", 17);
        const char *message = mano_locale_tr(locale, "errSaveFailed", 13);

        mano_game_show_error(game, title, strlen(title), message,
                             strlen(message));

        return;
    }

    mano_script_editor_host_mark_saved(host);
}

void mano_script_editor_host_mark_saved(const mano_script_editor_host_t *host) {
    mano_script_state_t *state =
        mano_game_script_view(mano_script_editor_host_owner(host));

    if (state != NULL) {
        mano_script_state_set_saved_hold(state, 1.2F);
    }
}

void mano_script_editor_host_apply_actor_change(
    const mano_script_editor_host_t *host,
    mano_script_edit_speaker_field_t target, int index) {
    mano_script_line_t *line = mano_script_editor_host_selected_line(host);

    if (line == NULL || target.row >= line->actors.count) {
        return;
    }

    mano_script_actor_t *actor = &line->actors.items[target.row];

    if (target.field == 0) {
        mano_script_character_choice_list_t choices =
            mano_script_editor_host_character_choices(host);

        if (index <= 0 || (size_t)index > choices.count) {
            free(actor->character_id);
            actor->character_id = NULL;
            free(actor->expression);
            actor->expression = NULL;
        } else {
            const mano_script_character_choice_t *choice =
                &choices.items[(size_t)index - 1U];

            free(actor->character_id);

            actor->character_id =
                choice->id != NULL
                    ? mano_script_strdup(choice->id, strlen(choice->id))
                    : NULL;

            mano_text_list_t expressions =
                mano_script_editor_host_expression_choices(
                    host, actor->character_id,
                    actor->character_id != NULL ? strlen(actor->character_id)
                                                : 0);

            free(actor->expression);

            actor->expression =
                expressions.count > 0
                    ? mano_script_strdup(expressions.items[0],
                                         strlen(expressions.items[0]))
                    : NULL;

            mano_text_list_destroy(&expressions);
        }

        mano_script_character_choice_list_destroy(&choices);
    } else if (target.field == 1) {
        mano_text_list_t expressions =
            mano_script_editor_host_expression_choices(
                host, actor->character_id,
                actor->character_id != NULL ? strlen(actor->character_id) : 0);

        if (index >= 0 && (size_t)index < expressions.count) {
            free(actor->expression);

            actor->expression =
                mano_script_strdup(expressions.items[(size_t)index],
                                   strlen(expressions.items[(size_t)index]));
        } else {
            free(actor->expression);
            actor->expression = NULL;
        }

        mano_text_list_destroy(&expressions);
    } else {
        if (line->actors.count == 2) {
            actor->position = index == 0 ? 1 : 2;
        } else if (index < 0) {
            actor->position = 0;
        } else if (index > 2) {
            actor->position = 2;
        } else {
            actor->position = index;
        }
    }

    mano_script_editor_host_save_script(host);
}

void mano_script_editor_host_run_scene_op(const mano_script_editor_host_t *host,
                                          mano_script_edit_op_t op) {
    mano_game_t *game = mano_script_editor_host_owner(host);

    mano_script_document_t *script =
        mano_script_editor_host_current_script(host);

    mano_script_state_t *state = mano_game_script_view(game);

    if (script == NULL || state == NULL) {
        return;
    }

    const size_t count = script->scenes.count;

    const size_t at = mano_script_state_scene_index(state) < count
                          ? mano_script_state_scene_index(state)
                          : count;

    if (op == MANO_SCRIPT_EDIT_OP_DELETE) {
        if (at < count) {
            mano_script_editor_host_open_delete(host, 0);
        }

        return;
    }

    size_t result = at;

    if (op == MANO_SCRIPT_EDIT_OP_ADD || op == MANO_SCRIPT_EDIT_OP_INSERT ||
        op == MANO_SCRIPT_EDIT_OP_DUPLICATE) {
        const bool copying = op == MANO_SCRIPT_EDIT_OP_DUPLICATE && at < count;
        char *name = NULL;
        bool has_map_scene = false;
        int map_scene = MANO_NO_MAP_SCENE_VALUE;

        if (copying) {
            name = mano_script_strdup(script->scenes.items[at].name,
                                      strlen(script->scenes.items[at].name));

            has_map_scene = script->scenes.items[at].has_map_scene;
            map_scene = script->scenes.items[at].map_scene;
        } else {
            mano_text_result_t generated = mano_script_scene_name(script);
            name = generated.text;
        }

        if (name == NULL) {
            return;
        }

        const int added = mano_script_document_scene_add(
            script, name, strlen(name), has_map_scene, map_scene);

        free(name);

        if (added < 0) {
            return;
        }

        const size_t from = (size_t)added;

        if (copying) {
            mano_script_document_t clone = {0};

            if (mano_script_document_clone(script, &clone) == MANO_OK &&
                at < clone.scenes.count) {
                mano_script_edit_destroy_scene(&script->scenes.items[from]);
                script->scenes.items[from] = clone.scenes.items[at];

                memset(&clone.scenes.items[at], 0,
                       sizeof(clone.scenes.items[at]));
            }

            mano_script_document_destroy(&clone);
        }

        if (op == MANO_SCRIPT_EDIT_OP_ADD) {
            result = from;
        } else {
            const size_t to = at + 1 < script->scenes.count
                                  ? at + 1
                                  : script->scenes.count - 1U;

            mano_script_document_scene_move(script, from, to);
            result = to;
        }
    } else if (op == MANO_SCRIPT_EDIT_OP_UP && at > 0) {
        mano_script_document_scene_move(script, at, at - 1U);
        result = at - 1U;
    } else if (op == MANO_SCRIPT_EDIT_OP_DOWN && at + 1 < count) {
        mano_script_document_scene_move(script, at, at + 1U);
        result = at + 1U;
    }

    mano_script_state_set_scene_index(state, result);
    mano_script_state_set_line_index(state, 0);
    mano_script_state_set_has_text_scene(state, false);
    mano_script_state_set_has_text_line(state, false);
    mano_script_editor_host_reset_column_scroll(host);
    mano_script_editor_host_save_script(host);
}

void mano_script_editor_host_run_line_op(const mano_script_editor_host_t *host,
                                         mano_script_edit_op_t op) {
    mano_game_t *game = mano_script_editor_host_owner(host);

    mano_script_document_t *script =
        mano_script_editor_host_current_script(host);

    mano_script_scene_entry_t *scene =
        mano_script_editor_host_selected_scene(host);

    mano_script_state_t *state = mano_game_script_view(game);

    if (script == NULL || scene == NULL || state == NULL) {
        return;
    }

    const size_t scene_index = mano_script_state_scene_index(state);
    const size_t count = scene->lines.count;

    const size_t at = mano_script_state_line_index(state) < count
                          ? mano_script_state_line_index(state)
                          : count;

    if (op == MANO_SCRIPT_EDIT_OP_DELETE) {
        if (at < count) {
            mano_script_editor_host_open_delete(host, 1);
        }

        return;
    }

    size_t result = at;

    if (op == MANO_SCRIPT_EDIT_OP_ADD || op == MANO_SCRIPT_EDIT_OP_INSERT ||
        op == MANO_SCRIPT_EDIT_OP_DUPLICATE) {
        const char *text = op == MANO_SCRIPT_EDIT_OP_DUPLICATE && at < count
                               ? scene->lines.items[at].text
                               : "";

        const int added = mano_script_document_line_add(script, scene_index,
                                                        text, strlen(text));

        if (added < 0) {
            return;
        }

        const size_t from = (size_t)added;

        if (op == MANO_SCRIPT_EDIT_OP_DUPLICATE && at < count) {
            mano_script_document_t clone = {0};

            if (mano_script_document_clone(script, &clone) == MANO_OK &&
                scene_index < clone.scenes.count &&
                at < clone.scenes.items[scene_index].lines.count) {
                mano_script_edit_destroy_line(&scene->lines.items[from]);

                scene->lines.items[from] =
                    clone.scenes.items[scene_index].lines.items[at];

                memset(&clone.scenes.items[scene_index].lines.items[at], 0,
                       sizeof(clone.scenes.items[scene_index].lines.items[at]));
            }

            mano_script_document_destroy(&clone);
        }

        if (op == MANO_SCRIPT_EDIT_OP_ADD) {
            result = from;
        } else {
            const size_t to =
                at + 1 < scene->lines.count ? at + 1 : scene->lines.count - 1U;

            mano_script_document_line_move(script, scene_index, from, to);
            result = to;
        }
    } else if (op == MANO_SCRIPT_EDIT_OP_UP && at > 0) {
        mano_script_document_line_move(script, scene_index, at, at - 1U);
        result = at - 1U;
    } else if (op == MANO_SCRIPT_EDIT_OP_DOWN && at + 1 < count) {
        mano_script_document_line_move(script, scene_index, at, at + 1U);
        result = at + 1U;
    }

    mano_script_state_set_line_index(state, result);
    mano_script_state_set_has_text_scene(state, false);
    mano_script_state_set_has_text_line(state, false);

    if (op == MANO_SCRIPT_EDIT_OP_ADD || op == MANO_SCRIPT_EDIT_OP_INSERT ||
        op == MANO_SCRIPT_EDIT_OP_DUPLICATE) {
        mano_script_editor_host_reset_column_scroll(host);
    }

    mano_script_editor_host_save_script(host);
}

void mano_script_editor_host_open_delete(const mano_script_editor_host_t *host,
                                         int target) {
    mano_script_state_t *state =
        mano_game_script_view(mano_script_editor_host_owner(host));

    if (state == NULL) {
        return;
    }

    mano_script_state_set_delete_target(state, target);
    mano_fade_sync(mano_script_state_delete_modal(state), true);
}

void mano_script_edit_panel_sync_line_text(const mano_script_state_t *state,
                                           const mano_script_line_t *line) {
    if (mano_script_state_has_text_scene(state) &&
        mano_script_state_has_text_line(state) &&
        mano_script_state_text_scene_value(state) ==
            mano_script_state_scene_index(state) &&
        mano_script_state_text_line_value(state) ==
            mano_script_state_line_index(state)) {
        return;
    }

    mano_script_state_set_text_scene_value(
        state, mano_script_state_scene_index(state));

    mano_script_state_set_text_line_value(state,
                                          mano_script_state_line_index(state));

    mano_text_buffer_t *buffer = mano_script_state_line_text(state);
    const char *text = line != NULL && line->text != NULL ? line->text : "";
    const size_t size = strlen(text);
    const size_t capacity = size + 1U;

    char *block = NULL;

    if (capacity > buffer->capacity) {
        block = realloc(buffer->data, capacity);
    } else {
        block = buffer->data;
    }

    if (block == NULL) {
        return;
    }

    memcpy(block, text, size + 1U);
    buffer->data = block;
    buffer->size = size;
    buffer->capacity = capacity;
}
