#ifndef MANO_GAME_ITEM_ITEM_TYPES_H
#define MANO_GAME_ITEM_ITEM_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/sha256_digest_types.h"

/// Where one item currently sits. A scene location names a map scene, a
/// unique-role location outlives whoever plays that role, and a player location
/// keeps the identity pair plus character name of a person or computer player.
typedef enum mano_item_location_kind {
    MANO_ITEM_LOCATION_SCENE = 0,
    MANO_ITEM_LOCATION_UNIQUE_ROLE,
    MANO_ITEM_LOCATION_PLAYER,
} mano_item_location_kind_t;

/// The unique role one item location hangs on: the role's character id and the
/// display name it currently carries. Both texts are borrowed for the call.
typedef struct mano_item_role_key {
    const char *character_id;
    size_t character_id_size;
    const char *name;
    size_t name_size;
} mano_item_role_key_t;

/// The identity of one person or computer player as an item location keys it:
/// the persistent UUID, the nickname and the character currently played. The
/// UUID is empty where this machine cannot know it. Every text is borrowed for
/// the call.
typedef struct mano_item_player_key {
    const char *uuid;
    size_t uuid_size;
    const char *nickname;
    size_t nickname_size;
    const char *character_name;
    size_t character_name_size;
} mano_item_player_key_t;

/// One item location. The text members are NUL-terminated blocks the location
/// owns, NULL when empty; release the location with
/// `mano_item_location_destroy`.
typedef struct mano_item_location {
    mano_item_location_kind_t kind;
    int32_t scene;
    char *character_id;
    char *player_uuid;
    char *nickname;
    char *character_name;
} mano_item_location_t;

/// One admin-created item. The text members are NUL-terminated blocks the
/// definition owns, NULL when empty; release the definition with
/// `mano_item_definition_destroy`.
typedef struct mano_item_definition {
    uint32_t id;
    char *name;
    char *description;
    bool has_image;
    mano_sha256_digest_t image_hash;
    uint32_t image_size;
    mano_item_location_t where;
} mano_item_definition_t;

/// The server-authoritative item actions a player may ask the room to run.
typedef enum mano_item_action_kind {
    MANO_ITEM_ACTION_SHOW = 0,
    MANO_ITEM_ACTION_GIVE,
    MANO_ITEM_ACTION_DROP,
    MANO_ITEM_ACTION_SEARCH,
} mano_item_action_kind_t;

/// One requested action's targets: the item it names, zero for a scene-wide
/// search, and the receiver player id a give names, zero otherwise. One struct
/// because two bare ids would compile swapped and move the wrong item.
typedef struct mano_item_action_request {
    uint32_t item;
    uint32_t target;
} mano_item_action_request_t;

/// Whose view an action line renders for. Room is the public scene line, Actor
/// the initiating player's own line, and Target the receiver's line.
typedef enum mano_item_action_view {
    MANO_ITEM_ACTION_VIEW_ROOM = 0,
    MANO_ITEM_ACTION_VIEW_ACTOR,
    MANO_ITEM_ACTION_VIEW_TARGET,
} mano_item_action_view_t;

/// One action outcome the server turns into a room system line. `found` tells
/// a search that picked something up from one that found nothing; the name and
/// description carry everything a receiver needs without looking up the item.
/// The text members are NUL-terminated blocks the event owns, NULL when empty;
/// release the event with `mano_item_action_event_destroy`.
typedef struct mano_item_action_event {
    mano_item_action_kind_t kind;
    mano_item_action_view_t view;
    uint32_t actor;
    uint32_t item;
    uint32_t target;
    int32_t scene;
    bool found;
    bool has_image;
    mano_sha256_digest_t image_hash;
    uint32_t image_size;
    char *item_name;
    char *item_description;
    char *actor_name;
    char *actor_nickname;
    char *target_name;
} mano_item_action_event_t;

/// Who may hold an item: the persistent UUID when this machine knows it, plus
/// the nickname and the character currently played. The UUID is empty for
/// another player in the room, which carries no UUID on the wire, so the shared
/// identity then falls back to the nickname and character pair. Every text is
/// borrowed for the call.
typedef struct mano_item_holder_identity {
    const char *uuid;
    size_t uuid_size;
    const char *nickname;
    size_t nickname_size;
    const char *character_id;
    size_t character_id_size;
    const char *character_name;
    size_t character_name_size;
} mano_item_holder_identity_t;

/// The admin request one item outcome answers, so the item screen matches a
/// result to the dialog or row that asked for it.
typedef enum mano_item_admin_action {
    MANO_ITEM_ADMIN_CREATE = 0,
    MANO_ITEM_ADMIN_UPDATE,
    MANO_ITEM_ADMIN_DELETE,
    MANO_ITEM_ADMIN_ACTION,
} mano_item_admin_action_t;

/// One authoritative admin item outcome the client keeps for the item screen:
/// the item it changed, whether the room accepted it and the localization key
/// of the reason it refused. `reason_key` is owned and NULL when absent;
/// release the record with `mano_item_admin_result_destroy`.
typedef struct mano_item_admin_result {
    uint64_t sequence;
    bool ok;
    mano_item_admin_action_t action;
    uint32_t item_id;
    char *reason_key;
} mano_item_admin_result_t;

/// One prepared item image the client offers to the room: the content hash,
/// its size and the catalog relative name an item definition carries. `rel` is
/// owned and NULL when absent; release the record with
/// `mano_item_image_upload_destroy`.
typedef struct mano_item_image_upload {
    uint64_t sequence;
    bool ok;
    mano_sha256_digest_t hash;
    uint32_t size;
    char *rel;
} mano_item_image_upload_t;

#endif // MANO_GAME_ITEM_ITEM_TYPES_H
