#ifndef MANO_GAME_ITEM_ITEM_H
#define MANO_GAME_ITEM_ITEM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/sha256.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/game/item/item_types.h"

/// Most items one server keeps in memory at once.
#define MANO_ITEM_MAX_ITEMS 256U

/// Largest stored item name, in bytes.
#define MANO_ITEM_NAME_CAPACITY 64U

/// Largest stored item description, in bytes.
#define MANO_ITEM_DESCRIPTION_CAPACITY 1024U

/// Largest item image, in bytes, the server accepts and the normalizer emits.
#define MANO_ITEM_IMAGE_LIMIT 102400U

/// Size of an item image content hash, in bytes.
#define MANO_ITEM_HASH_SIZE 32U

/// The indices of `items` that `holder` holds, in list order, so a backpack
/// view filters without repeating the location matching.
typedef struct mano_item_index_list {
    size_t *items;
    size_t count;
    size_t capacity;
} mano_item_index_list_t;

/// Builds a scene location. The text members start empty (NULL).
/// @param out Receives the location, replacing its contents.
/// @param index Map scene index.
/// @return OK, or ERR_INVALID for a NULL `out`.
mano_status_t mano_item_location_at_scene(mano_item_location_t *out,
                                          int32_t index);

/// Builds a unique-role location, copying the role's id and name.
/// @param out Receives the location, replacing its contents.
/// @param role Borrowed role key; copied into the location.
/// @return OK, ERR_INVALID for a NULL argument or a NULL text with a non-zero
/// size, or ERR_ALLOC.
mano_status_t mano_item_location_at_role(mano_item_location_t *out,
                                         const mano_item_role_key_t *role);

/// Builds a player location, copying the UUID, nickname and character name.
/// @param out Receives the location, replacing its contents.
/// @param who Borrowed identity; copied into the location.
/// @return OK, ERR_INVALID for a NULL argument or a NULL text with a non-zero
/// size, or ERR_ALLOC.
mano_status_t mano_item_location_at_player(mano_item_location_t *out,
                                           const mano_item_player_key_t *who);

/// Releases the texts `location` owns; NULL is a no-op.
void mano_item_location_destroy(mano_item_location_t *location);

/// Releases the texts `definition` owns; NULL is a no-op.
void mano_item_definition_destroy(mano_item_definition_t *definition);

/// Releases the texts `event` owns; NULL is a no-op.
void mano_item_action_event_destroy(mano_item_action_event_t *event);

/// Releases the text `result` owns; NULL is a no-op.
void mano_item_admin_result_destroy(mano_item_admin_result_t *result);

/// Releases the text `upload` owns; NULL is a no-op.
void mano_item_image_upload_destroy(mano_item_image_upload_t *upload);

/// True when `where` is the exact identity key of one person or computer
/// player: UUID, nickname and current character name all participate.
/// @param where Borrowed location; must not be NULL.
/// @param uuid Borrowed player UUID.
/// @param uuid_size Byte count of `uuid`.
/// @param nick Borrowed nickname.
/// @param nick_size Byte count of `nick`.
/// @param character Borrowed character name.
/// @param character_size Byte count of `character`.
/// @return True when all three match a player location.
bool mano_item_same_player_identity(const mano_item_location_t *where,
                                    const char *uuid, size_t uuid_size,
                                    const char *nick, size_t nick_size,
                                    const char *character,
                                    size_t character_size);

/// True when `where` names the same unique role id and display name.
/// @param where Borrowed location; must not be NULL.
/// @param role_id Borrowed role id.
/// @param role_id_size Byte count of `role_id`.
/// @param role_name Borrowed role display name.
/// @param role_name_size Byte count of `role_name`.
/// @return True when both match a unique-role location.
bool mano_item_same_role_identity(const mano_item_location_t *where,
                                  const char *role_id, size_t role_id_size,
                                  const char *role_name, size_t role_name_size);

/// True when both locations carry the same kind and complete location key.
/// @param left Borrowed location; must not be NULL.
/// @param right Borrowed location; must not be NULL.
/// @return True when both describe the same place.
bool mano_item_same_location(const mano_item_location_t *left,
                             const mano_item_location_t *right);

/// True when `where` is held by `holder`: a Player location matches the UUID
/// when both sides know it, or the nickname and character otherwise, while a
/// UniqueRole location matches the character the holder currently plays.
/// @param where Borrowed location; must not be NULL.
/// @param holder Borrowed holder identity; must not be NULL.
/// @return True when the holder owns the location.
bool mano_item_held_by(const mano_item_location_t *where,
                       const mano_item_holder_identity_t *holder);

/// Collects the indices of `items` that `holder` holds, in list order.
/// @param items Borrowed array of `count` definitions; may be NULL when
/// `count` is zero.
/// @param count Number of definitions in `items`.
/// @param holder Borrowed holder identity; must not be NULL.
/// @param out Receives the indices, replacing its contents; the caller frees
/// `out->items` with `free`.
/// @return OK, ERR_INVALID for a NULL `items` with a non-zero `count`, a NULL
/// `holder` or `out`, or ERR_ALLOC, which leaves `out` empty.
mano_status_t mano_item_held_indices(const mano_item_definition_t *items,
                                     size_t count,
                                     const mano_item_holder_identity_t *holder,
                                     mano_item_index_list_t *out);

/// The relative name an item image takes in the content-addressed catalog:
/// `item/item-<hex>.webp`.
/// @param hash The image content digest.
/// @return OK and the relative name, which the caller frees; ERR_ALLOC when it
/// cannot be allocated.
mano_text_result_t mano_item_image_rel(mano_sha256_digest_t hash);

#endif // MANO_GAME_ITEM_ITEM_H
