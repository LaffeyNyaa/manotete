#include "manotete/game/item/item.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/sha256.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/game/data/text.h"
#include "manotete/game/item/item_types.h"
#include "manotete/game/text/builder.h"

void mano_item_location_destroy(mano_item_location_t *location) {
    if (location == NULL) {
        return;
    }

    mano_text_release(&location->character_id);
    mano_text_release(&location->player_uuid);
    mano_text_release(&location->nickname);
    mano_text_release(&location->character_name);
}

void mano_item_definition_destroy(mano_item_definition_t *definition) {
    if (definition == NULL) {
        return;
    }

    mano_text_release(&definition->name);
    mano_text_release(&definition->description);
    mano_item_location_destroy(&definition->where);
}

void mano_item_action_event_destroy(mano_item_action_event_t *event) {
    if (event == NULL) {
        return;
    }

    mano_text_release(&event->item_name);
    mano_text_release(&event->item_description);
    mano_text_release(&event->actor_name);
    mano_text_release(&event->actor_nickname);
    mano_text_release(&event->target_name);
}

void mano_item_admin_result_destroy(mano_item_admin_result_t *result) {
    if (result == NULL) {
        return;
    }

    mano_text_release(&result->reason_key);
}

void mano_item_image_upload_destroy(mano_item_image_upload_t *upload) {
    if (upload == NULL) {
        return;
    }

    mano_text_release(&upload->rel);
}

mano_status_t mano_item_location_at_scene(mano_item_location_t *out,
                                          int32_t index) {
    if (out == NULL) {
        return MANO_ERR_INVALID;
    }

    *out = (mano_item_location_t){0};
    out->kind = MANO_ITEM_LOCATION_SCENE;
    out->scene = index;
    return MANO_OK;
}

mano_status_t mano_item_location_at_role(mano_item_location_t *out,
                                         const mano_item_role_key_t *role) {
    if (out == NULL || role == NULL) {
        return MANO_ERR_INVALID;
    }

    mano_item_location_t built = {0};
    built.kind = MANO_ITEM_LOCATION_UNIQUE_ROLE;

    mano_status_t status = mano_text_copy(
        role->character_id, role->character_id_size, &built.character_id);

    if (status == MANO_OK) {
        status =
            mano_text_copy(role->name, role->name_size, &built.character_name);
    }

    if (status != MANO_OK) {
        mano_item_location_destroy(&built);
        return status;
    }

    *out = built;
    return MANO_OK;
}

mano_status_t mano_item_location_at_player(mano_item_location_t *out,
                                           const mano_item_player_key_t *who) {
    if (out == NULL || who == NULL) {
        return MANO_ERR_INVALID;
    }

    mano_item_location_t built = {0};
    built.kind = MANO_ITEM_LOCATION_PLAYER;

    mano_status_t status =
        mano_text_copy(who->uuid, who->uuid_size, &built.player_uuid);

    if (status == MANO_OK) {
        status =
            mano_text_copy(who->nickname, who->nickname_size, &built.nickname);
    }

    if (status == MANO_OK) {
        status = mano_text_copy(who->character_name, who->character_name_size,
                                &built.character_name);
    }

    if (status != MANO_OK) {
        mano_item_location_destroy(&built);
        return status;
    }

    *out = built;
    return MANO_OK;
}

bool mano_item_same_player_identity(const mano_item_location_t *where,
                                    const char *uuid, size_t uuid_size,
                                    const char *nick, size_t nick_size,
                                    const char *character,
                                    size_t character_size) {
    return where->kind == MANO_ITEM_LOCATION_PLAYER &&
           mano_text_equals(where->player_uuid, uuid, uuid_size) &&
           mano_text_equals(where->nickname, nick, nick_size) &&
           mano_text_equals(where->character_name, character, character_size);
}

bool mano_item_same_role_identity(const mano_item_location_t *where,
                                  const char *role_id, size_t role_id_size,
                                  const char *role_name,
                                  size_t role_name_size) {
    return where->kind == MANO_ITEM_LOCATION_UNIQUE_ROLE &&
           mano_text_equals(where->character_id, role_id, role_id_size) &&
           mano_text_equals(where->character_name, role_name, role_name_size);
}

bool mano_item_same_location(const mano_item_location_t *left,
                             const mano_item_location_t *right) {
    if (left->kind != right->kind) {
        return false;
    }

    switch (left->kind) {
    case MANO_ITEM_LOCATION_SCENE:
        return left->scene == right->scene;

    case MANO_ITEM_LOCATION_UNIQUE_ROLE:
        return mano_text_same(left->character_id, right->character_id) &&
               mano_text_same(left->character_name, right->character_name);

    case MANO_ITEM_LOCATION_PLAYER:
        return mano_text_same(left->player_uuid, right->player_uuid) &&
               mano_text_same(left->nickname, right->nickname) &&
               mano_text_same(left->character_name, right->character_name);
    }

    return false;
}

bool mano_item_held_by(const mano_item_location_t *where,
                       const mano_item_holder_identity_t *holder) {
    switch (where->kind) {
    case MANO_ITEM_LOCATION_UNIQUE_ROLE:
        return mano_text_equals(where->character_id, holder->character_id,
                                holder->character_id_size) &&
               mano_text_equals(where->character_name, holder->character_name,
                                holder->character_name_size);

    case MANO_ITEM_LOCATION_PLAYER:
        if (holder->uuid_size != 0U) {
            return mano_text_equals(where->player_uuid, holder->uuid,
                                    holder->uuid_size);
        }

        return holder->nickname_size != 0U &&
               mano_text_equals(where->nickname, holder->nickname,
                                holder->nickname_size) &&
               mano_text_equals(where->character_name, holder->character_name,
                                holder->character_name_size);

    case MANO_ITEM_LOCATION_SCENE:
        return false;
    }

    return false;
}

mano_status_t mano_item_held_indices(const mano_item_definition_t *items,
                                     size_t count,
                                     const mano_item_holder_identity_t *holder,
                                     mano_item_index_list_t *out) {
    if ((items == NULL && count != 0U) || holder == NULL || out == NULL) {
        return MANO_ERR_INVALID;
    }

    *out = (mano_item_index_list_t){NULL, 0U, 0U};

    for (size_t index = 0U; index < count; ++index) {
        if (!mano_item_held_by(&items[index].where, holder)) {
            continue;
        }

        if (out->count == out->capacity) {
            const size_t grown_capacity =
                out->capacity != 0U ? out->capacity * 2U : 4U;

            size_t *grown =
                realloc(out->items, grown_capacity * sizeof(size_t));

            if (grown == NULL) {
                free(out->items);
                *out = (mano_item_index_list_t){NULL, 0U, 0U};
                return MANO_ERR_ALLOC;
            }

            out->items = grown;
            out->capacity = grown_capacity;
        }

        out->items[out->count] = index;
        out->count += 1U;
    }

    return MANO_OK;
}

mano_text_result_t mano_item_image_rel(mano_sha256_digest_t hash) {
    char hex[65];

    mano_sha256_hex(hash, hex);

    mano_text_builder_t builder;

    mano_text_builder_init(&builder);

    mano_status_t status =
        mano_text_builder_append_cstr(&builder, "item/item-");

    if (status == MANO_OK) {
        status = mano_text_builder_append_cstr(&builder, hex);
    }

    if (status == MANO_OK) {
        status = mano_text_builder_append_cstr(&builder, ".webp");
    }

    if (status != MANO_OK) {
        mano_text_builder_release(&builder);
        const mano_text_result_t failed = {status, NULL};
        return failed;
    }

    return mano_text_builder_finish(&builder);
}
