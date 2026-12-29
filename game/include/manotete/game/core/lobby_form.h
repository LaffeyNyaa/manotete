#ifndef MANO_GAME_CORE_LOBBY_FORM_H
#define MANO_GAME_CORE_LOBBY_FORM_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/game/core/lobby_form_types.h"
#include "manotete/game/core/settings.h"
#include "manotete/game/data/store.h"

/// Owns the new-game and join lobby form and its role mapping.
typedef struct mano_lobby_form mano_lobby_form_t;

/// Creates an empty lobby form.
mano_lobby_form_t *mano_lobby_form_create(void);

/// Releases the form and its prepared roles. NULL is a no-op.
void mano_lobby_form_destroy(mano_lobby_form_t *form);

/// Copies the saved lobby roles whose character still exists into `roles`,
/// in saved order, so the room form never offers a role for a deleted
/// character.
/// @param saved Roles persisted in the settings file.
/// @param characters Characters currently in the store.
/// @param roles Prepared role list to append to.
/// @return True on success, false on allocation failure.
bool mano_lobby_form_assign_lobby_roles(const mano_lobby_role_list_t *saved,
                                        const mano_character_t *characters,
                                        size_t character_count,
                                        mano_lobby_host_role_list_t *roles);

/// Redirects the saved lobby character and prepared roles to a character whose
/// folder id changed; true when anything referenced the old id.
bool mano_lobby_form_remap_lobby_character(
    mano_lobby_form_t *form, const char *old_id, size_t old_id_size,
    const char *new_id, size_t new_id_size, mano_settings_t *saved);

/// Copies the saved new-game options into the lobby form.
void mano_lobby_form_fill_from_settings(mano_lobby_form_t *form,
                                        const mano_settings_t *saved,
                                        const char *default_room_name,
                                        size_t default_room_name_size);

/// Copies the lobby form into the saved options; an empty room name means the
/// form was never filled, so the rest of its fields stay as saved.
void mano_lobby_form_store_to_settings(const mano_lobby_form_t *form,
                                       mano_settings_t *saved,
                                       const mano_character_t *characters,
                                       size_t character_count,
                                       const char *nickname,
                                       size_t nickname_size);

/// Prepares the room fields for hosting the map at `map_index` from the saved
/// options and the store; mirrors `lobby_form::fill_room` in the C++ backup.
void mano_lobby_form_fill_room(mano_lobby_form_t *form,
                               const mano_store_t *data, size_t map_index,
                               const mano_settings_t *saved);

/// @return Borrowed mutable lobby state.
mano_lobby_state_t *mano_lobby_form_state(mano_lobby_form_t *form);

const mano_lobby_state_t *
mano_lobby_form_state_const(const mano_lobby_form_t *form);

#endif // MANO_GAME_CORE_LOBBY_FORM_H
