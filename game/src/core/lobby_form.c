#include "manotete/game/core/lobby_form.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/game/net/protocol_core.h"

struct mano_lobby_form {
    mano_lobby_state_t lobby;
};

static void copy_bounded(char *out, size_t capacity, const char *text,
                         size_t size) {
    if (capacity == 0U) {
        return;
    }

    if (text == NULL) {
        size = 0U;
    } else if (size == 0U) {
        size = strlen(text);
    }

    if (size >= capacity) {
        size = capacity - 1U;
    }

    memcpy(out, text, size);
    out[size] = '\0';
}

static bool text_equals(const char *value, const char *expected,
                        size_t expected_size) {
    if (value == NULL || expected == NULL) {
        return false;
    }

    return strlen(value) == expected_size &&
           memcmp(value, expected, expected_size) == 0;
}

static int clamp_capacity(int value) {
    if (value < 1) {
        return 1;
    }

    if ((unsigned int)value > MANO_MAX_PLAYERS) {
        return (int)MANO_MAX_PLAYERS;
    }

    return value;
}

static char *dup_text(const char *text, size_t size) {
    char *copy;

    if (size == 0U) {
        return NULL;
    }

    copy = malloc(size + 1U);

    if (copy == NULL) {
        return NULL;
    }

    memcpy(copy, text, size);
    copy[size] = '\0';
    return copy;
}

void mano_lobby_state_init(mano_lobby_state_t *state) {
    if (state == NULL) {
        return;
    }

    memset(state, 0, sizeof(*state));
    state->capacity = 1;
    state->port = 13131;
}

void mano_lobby_state_destroy(mano_lobby_state_t *state) {
    if (state == NULL) {
        return;
    }

    mano_lobby_host_role_list_destroy(&state->prepared_roles);
    mano_lobby_host_role_list_destroy(&state->prepared_snapshot);
    memset(state, 0, sizeof(*state));
}

void mano_lobby_host_role_list_destroy(mano_lobby_host_role_list_t *list) {
    size_t index;

    if (list == NULL) {
        return;
    }

    for (index = 0U; index < list->count; ++index) {
        free(list->items[index].character_id);
    }

    free(list->items);
    list->items = NULL;
    list->count = 0U;
    list->capacity = 0U;
}

bool mano_lobby_host_role_list_copy(mano_lobby_host_role_list_t *list,
                                    const mano_lobby_host_role_t *roles,
                                    size_t count) {
    mano_lobby_host_role_list_t next;
    size_t index;

    if (list == NULL || (roles == NULL && count != 0U)) {
        return false;
    }

    memset(&next, 0, sizeof(next));

    if (count != 0U) {
        next.items = calloc(count, sizeof(*next.items));

        if (next.items == NULL) {
            return false;
        }

        next.capacity = count;

        for (index = 0U; index < count; ++index) {
            const char *id = roles[index].character_id;
            size_t size = id == NULL ? 0U : strlen(id);

            if (size != 0U) {
                next.items[index].character_id = dup_text(id, size);

                if (next.items[index].character_id == NULL) {
                    mano_lobby_host_role_list_destroy(&next);
                    return false;
                }
            }

            next.items[index].unique = roles[index].unique;
            ++next.count;
        }
    }

    mano_lobby_host_role_list_destroy(list);
    *list = next;
    return true;
}

mano_lobby_form_t *mano_lobby_form_create(void) {
    mano_lobby_form_t *form = calloc(1U, sizeof(*form));

    if (form == NULL) {
        return NULL;
    }

    mano_lobby_state_init(&form->lobby);
    return form;
}

void mano_lobby_form_destroy(mano_lobby_form_t *form) {
    if (form == NULL) {
        return;
    }

    mano_lobby_state_destroy(&form->lobby);
    free(form);
}

bool mano_lobby_form_assign_lobby_roles(mano_lobby_role_list_t *saved,
                                        const mano_character_t *characters,
                                        size_t character_count,
                                        mano_lobby_host_role_list_t *roles) {
    size_t index;
    size_t character_index;

    if (roles == NULL) {
        return false;
    }

    for (index = 0U; saved != NULL && index < saved->count; ++index) {
        const char *id = saved->items[index].character_id;

        if (id == NULL) {
            continue;
        }

        for (character_index = 0U; character_index < character_count;
             ++character_index) {
            if (characters[character_index].id != NULL &&
                strcmp(characters[character_index].id, id) == 0) {
                break;
            }
        }

        if (character_index == character_count) {
            continue;
        }

        if (roles->count == roles->capacity) {
            size_t capacity = roles->capacity == 0U ? 8U : roles->capacity * 2U;

            mano_lobby_host_role_t *items =
                realloc(roles->items, capacity * sizeof(*items));

            if (items == NULL) {
                return false;
            }

            roles->items = items;
            roles->capacity = capacity;
        }

        roles->items[roles->count].character_id = dup_text(id, strlen(id));

        if (roles->items[roles->count].character_id == NULL) {
            return false;
        }

        roles->items[roles->count].unique = saved->items[index].unique;
        ++roles->count;
    }

    return true;
}

bool mano_lobby_form_remap_lobby_character(
    mano_lobby_form_t *form, const char *old_id, size_t old_id_size,
    const char *new_id, size_t new_id_size, const mano_settings_t *saved) {
    bool changed = false;
    size_t index;

    if (form == NULL || old_id == NULL || new_id == NULL ||
        (old_id_size == new_id_size &&
         memcmp(old_id, new_id, old_id_size) == 0)) {
        return false;
    }

    if (saved != NULL &&
        text_equals(saved->lobby_character_id, old_id, old_id_size)) {
        if (mano_settings_set_text(&saved->lobby_character_id, new_id,
                                   new_id_size) == MANO_OK) {
            changed = true;
        }
    }

    if (saved != NULL) {
        for (index = 0U; index < saved->lobby_roles.count; ++index) {
            if (text_equals(saved->lobby_roles.items[index].character_id,
                            old_id, old_id_size)) {
                char *replacement = dup_text(new_id, new_id_size);

                if (replacement == NULL) {
                    return changed;
                }

                free(saved->lobby_roles.items[index].character_id);
                saved->lobby_roles.items[index].character_id = replacement;
                changed = true;
            }
        }
    }

    for (index = 0U; index < form->lobby.prepared_roles.count; ++index) {
        if (text_equals(form->lobby.prepared_roles.items[index].character_id,
                        old_id, old_id_size)) {
            char *replacement = dup_text(new_id, new_id_size);

            if (replacement == NULL) {
                return changed;
            }

            free(form->lobby.prepared_roles.items[index].character_id);
            form->lobby.prepared_roles.items[index].character_id = replacement;
        }
    }

    return changed;
}

void mano_lobby_form_fill_from_settings(mano_lobby_form_t *form,
                                        const mano_settings_t *saved,
                                        const char *default_room_name,
                                        size_t default_room_name_size) {
    if (form == NULL || saved == NULL) {
        return;
    }

    const char *password = mano_settings_text(saved->lobby_admin_password);

    if (mano_settings_text(saved->lobby_room_name)[0] != '\0') {
        copy_bounded(form->lobby.room_name, sizeof(form->lobby.room_name),
                     saved->lobby_room_name, 0U);
    } else {
        if (default_room_name == NULL) {
            default_room_name =
                mano_locale_tr(mano_locale_instance(), "defaultRoomName",
                               sizeof("defaultRoomName") - 1U);
            default_room_name_size = 0U;
        }

        copy_bounded(form->lobby.room_name, sizeof(form->lobby.room_name),
                     default_room_name, default_room_name_size);
    }

    form->lobby.capacity = clamp_capacity(saved->lobby_capacity);

    copy_bounded(form->lobby.admin_password, sizeof(form->lobby.admin_password),
                 password[0] != '\0' ? password : MANO_DEFAULT_ADMIN_PASSWORD,
                 0U);

    form->lobby.port = saved->lobby_port >= 1 && saved->lobby_port <= 65535
                           ? saved->lobby_port
                           : 13131;

    copy_bounded(form->lobby.join_address, sizeof(form->lobby.join_address),
                 "127.0.0.1:13131", 0U);

    form->lobby.host_roles = saved->lobby_host_roles;
    form->lobby.bots = saved->bots;
}

void mano_lobby_form_store_to_settings(const mano_lobby_form_t *form,
                                       mano_settings_t *saved,
                                       const mano_character_t *characters,
                                       size_t character_count,
                                       const char *nickname,
                                       size_t nickname_size) {
    size_t index;
    mano_lobby_role_t *roles;

    if (form == NULL || saved == NULL) {
        return;
    }

    saved->lobby_host_roles = form->lobby.host_roles;
    saved->bots = form->lobby.bots;

    if (form->lobby.prepared_roles.count == 0U) {
        mano_settings_set_lobby_roles(&saved->lobby_roles, NULL, 0U);
    } else {
        roles = calloc(form->lobby.prepared_roles.count, sizeof(*roles));

        if (roles != NULL) {
            for (index = 0U; index < form->lobby.prepared_roles.count;
                 ++index) {
                roles[index].character_id =
                    form->lobby.prepared_roles.items[index].character_id;

                roles[index].unique =
                    form->lobby.prepared_roles.items[index].unique;
            }

            mano_settings_set_lobby_roles(&saved->lobby_roles, roles,
                                          form->lobby.prepared_roles.count);

            free(roles);
        }
    }

    if (form->lobby.room_name[0] == '\0') {
        return;
    }

    mano_settings_set_text(&saved->lobby_room_name, form->lobby.room_name,
                           strlen(form->lobby.room_name));

    saved->lobby_capacity = form->lobby.capacity;

    if (form->lobby.admin_password[0] != '\0') {
        mano_settings_set_text(&saved->lobby_admin_password,
                               form->lobby.admin_password,
                               strlen(form->lobby.admin_password));
    }

    saved->lobby_port = form->lobby.port;

    if (form->lobby.character_index < character_count &&
        characters[form->lobby.character_index].id != NULL) {
        const char *id = characters[form->lobby.character_index].id;
        mano_settings_set_text(&saved->lobby_character_id, id, strlen(id));
    }

    mano_settings_set_text(&saved->nickname, nickname, nickname_size);
}

void mano_lobby_form_fill_room(mano_lobby_form_t *form,
                               const mano_store_t *data, size_t map_index,
                               const mano_settings_t *saved) {
    const mano_map_t *map_data;
    const char *room_name;
    const mano_character_list_t *characters;

    if (form == NULL || data == NULL || saved == NULL) {
        return;
    }

    map_data = mano_store_map_const_at(data, map_index);

    if (map_data == NULL) {
        return;
    }

    const char *default_room_name =
        mano_locale_tr(mano_locale_instance(), "defaultRoomName",
                       sizeof("defaultRoomName") - 1U);
    const char *saved_password =
        mano_settings_text(saved->lobby_admin_password);

    room_name = mano_settings_text(saved->lobby_room_name)[0] != '\0'
                    ? saved->lobby_room_name
                    : (default_room_name != NULL && default_room_name[0] != '\0'
                           ? default_room_name
                           : map_data->name);

    copy_bounded(form->lobby.room_name, sizeof(form->lobby.room_name),
                 room_name, 0U);

    copy_bounded(form->lobby.admin_password, sizeof(form->lobby.admin_password),
                 saved_password[0] != '\0' ? saved_password
                                           : MANO_DEFAULT_ADMIN_PASSWORD,
                 0U);

    form->lobby.capacity = clamp_capacity(saved->lobby_capacity);
    form->lobby.port = saved->lobby_port;
    form->lobby.map_index = map_index;
    form->lobby.map_selected = true;
    form->lobby.host_roles = saved->lobby_host_roles;
    form->lobby.bots = saved->bots;

    characters = mano_store_characters(data);
    mano_lobby_host_role_list_destroy(&form->lobby.prepared_roles);

    if (characters != NULL) {
        (void)mano_lobby_form_assign_lobby_roles(
            &saved->lobby_roles, characters->items, characters->count,
            &form->lobby.prepared_roles);
    }
}

mano_lobby_state_t *mano_lobby_form_state(mano_lobby_form_t *form) {
    return form == NULL ? NULL : &form->lobby;
}

const mano_lobby_state_t *
mano_lobby_form_state_const(const mano_lobby_form_t *form) {
    return form == NULL ? NULL : &form->lobby;
}
