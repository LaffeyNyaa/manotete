#ifndef MANO_GAME_CORE_LOBBY_FORM_TYPES_H
#define MANO_GAME_CORE_LOBBY_FORM_TYPES_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/game/core/settings_types.h"
#include "manotete/game/data/model_types.h"

/// Size of the lobby chat message buffer.
#define MANO_LOBBY_MESSAGE_CAPACITY 160U

/// One host-supplied role for the room. `character_id` is owned, NULL when
/// empty.
typedef struct mano_lobby_host_role {
    char *character_id;
    bool unique;
} mano_lobby_host_role_t;

/// The role list prepared on the new-game form.
typedef struct mano_lobby_host_role_list {
    mano_lobby_host_role_t *items;
    size_t count;
    size_t capacity;
} mano_lobby_host_role_list_t;

/// The new-game and join lobby form, with fixed text buffers for SDL inputs.
typedef struct mano_lobby_state {
    char room_name[MANO_NAME_CAPACITY];
    int capacity;
    char admin_password[MANO_NAME_CAPACITY];
    int port;
    size_t map_index;
    bool map_selected;
    size_t character_index;
    char join_address[MANO_NAME_CAPACITY];
    char message[MANO_LOBBY_MESSAGE_CAPACITY];
    bool host_roles;
    bool bots;
    bool role_list_open;
    mano_lobby_host_role_list_t prepared_roles;
    mano_lobby_host_role_list_t prepared_snapshot;
} mano_lobby_state_t;

/// Initializes an empty lobby state.
void mano_lobby_state_init(mano_lobby_state_t *state);

/// Releases every prepared role and resets `state`.
void mano_lobby_state_destroy(mano_lobby_state_t *state);

/// Replaces the prepared role list with a copy of `roles`.
bool mano_lobby_host_role_list_copy(mano_lobby_host_role_list_t *list,
                                    const mano_lobby_host_role_t *roles,
                                    size_t count);

/// Releases every role in `list` and zeroes it.
void mano_lobby_host_role_list_destroy(mano_lobby_host_role_list_t *list);

#endif // MANO_GAME_CORE_LOBBY_FORM_TYPES_H
