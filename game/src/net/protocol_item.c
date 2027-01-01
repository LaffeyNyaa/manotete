#include "manotete/game/net/protocol_item.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/net/wire_writer.h"

static char *copy_wire_text(const char *field, size_t capacity) {
    size_t size = 0U;
    const char *text = mano_wire_text(field, capacity, &size);
    char *out = malloc(size + 1U);

    if (out == NULL) {
        return NULL;
    }

    memcpy(out, text, size);
    out[size] = '\0';
    return out;
}

bool mano_item_record_valid(const mano_message_item_record_t *record) {
    if (record == NULL || record->location_kind > MANO_ITEM_LOCATION_PLAYER ||
        record->has_image > 1U) {
        return false;
    }

    if (record->has_image != 0U) {
        return record->image_size > 0U &&
               record->image_size <= MANO_ITEM_IMAGE_LIMIT;
    }

    return true;
}

bool mano_item_action_request_valid(
    const mano_message_item_action_request_t *request) {
    return request != NULL &&
           request->action <= (uint8_t)MANO_ITEM_ACTION_SEARCH;
}

bool mano_item_result_valid(const mano_message_item_result_t *result) {
    if (result == NULL || result->ok > 1U ||
        result->action > (uint8_t)MANO_ITEM_ADMIN_ACTION) {
        return false;
    }

    return result->reason <= 7U;
}

bool mano_item_event_valid(const mano_message_item_event_t *message) {
    if (message == NULL || message->kind > (uint8_t)MANO_ITEM_ACTION_SEARCH ||
        message->view > (uint8_t)MANO_ITEM_ACTION_VIEW_TARGET ||
        message->found > 1U || message->has_image > 1U) {
        return false;
    }

    if (message->has_image != 0U) {
        return message->image_size > 0U &&
               message->image_size <= MANO_ITEM_IMAGE_LIMIT;
    }

    return true;
}

mano_message_item_record_t
mano_item_record_message(const mano_item_definition_t *source) {
    mano_message_item_record_t record;
    memset(&record, 0, sizeof(record));

    if (source == NULL) {
        return record;
    }

    record.id = source->id;
    record.location_kind = (uint8_t)source->where.kind;

    mano_wire_writer_t *writer =
        mano_wire_writer_create(record.name, sizeof(record.name));

    if (writer != NULL) {
        mano_wire_writer_copy(writer, source->name,
                              source->name != NULL ? strlen(source->name) : 0U);

        mano_wire_writer_destroy(writer);
    }

    writer =
        mano_wire_writer_create(record.description, sizeof(record.description));

    if (writer != NULL) {
        mano_wire_writer_copy(
            writer, source->description,
            source->description != NULL ? strlen(source->description) : 0U);

        mano_wire_writer_destroy(writer);
    }

    switch (source->where.kind) {
    case MANO_ITEM_LOCATION_SCENE:
        record.scene = source->where.scene;
        break;

    case MANO_ITEM_LOCATION_UNIQUE_ROLE:
        writer = mano_wire_writer_create(record.character_id,
                                         sizeof(record.character_id));

        if (writer != NULL) {
            mano_wire_writer_copy(writer, source->where.character_id,
                                  source->where.character_id != NULL
                                      ? strlen(source->where.character_id)
                                      : 0U);

            mano_wire_writer_destroy(writer);
        }

        writer = mano_wire_writer_create(record.character_name,
                                         sizeof(record.character_name));

        if (writer != NULL) {
            mano_wire_writer_copy(writer, source->where.character_name,
                                  source->where.character_name != NULL
                                      ? strlen(source->where.character_name)
                                      : 0U);

            mano_wire_writer_destroy(writer);
        }

        break;

    case MANO_ITEM_LOCATION_PLAYER:
        writer = mano_wire_writer_create(record.player_uuid,
                                         sizeof(record.player_uuid));

        if (writer != NULL) {
            mano_wire_writer_copy(writer, source->where.player_uuid,
                                  source->where.player_uuid != NULL
                                      ? strlen(source->where.player_uuid)
                                      : 0U);

            mano_wire_writer_destroy(writer);
        }

        writer =
            mano_wire_writer_create(record.nickname, sizeof(record.nickname));

        if (writer != NULL) {
            mano_wire_writer_copy(writer, source->where.nickname,
                                  source->where.nickname != NULL
                                      ? strlen(source->where.nickname)
                                      : 0U);

            mano_wire_writer_destroy(writer);
        }

        writer = mano_wire_writer_create(record.character_name,
                                         sizeof(record.character_name));

        if (writer != NULL) {
            mano_wire_writer_copy(writer, source->where.character_name,
                                  source->where.character_name != NULL
                                      ? strlen(source->where.character_name)
                                      : 0U);

            mano_wire_writer_destroy(writer);
        }

        break;
    }

    if (source->has_image) {
        record.has_image = 1U;
        record.image_size = source->image_size;
        memcpy(record.image_hash, source->image_hash.bytes, MANO_HASH_SIZE);
    }

    return record;
}

mano_status_t
mano_item_definition_from(const mano_message_item_record_t *record,
                          mano_item_definition_t *out) {
    if (record == NULL || out == NULL || !mano_item_record_valid(record)) {
        return MANO_ERR_INVALID;
    }

    memset(out, 0, sizeof(*out));
    out->id = record->id;
    out->name = copy_wire_text(record->name, sizeof(record->name));

    out->description =
        copy_wire_text(record->description, sizeof(record->description));

    if (record->has_image != 0U) {
        out->has_image = true;
        out->image_size = record->image_size;
        memcpy(out->image_hash.bytes, record->image_hash, MANO_HASH_SIZE);
    }

    switch ((mano_item_location_kind_t)record->location_kind) {
    case MANO_ITEM_LOCATION_SCENE:
        if (mano_item_location_at_scene(&out->where, record->scene) !=
            MANO_OK) {
            mano_item_definition_destroy(out);
            return MANO_ERR_ALLOC;
        }

        break;

    case MANO_ITEM_LOCATION_UNIQUE_ROLE: {
        size_t id_size = 0U;
        size_t name_size = 0U;

        const char *id = mano_wire_text(record->character_id,
                                        sizeof(record->character_id), &id_size);

        const char *name = mano_wire_text(
            record->character_name, sizeof(record->character_name), &name_size);

        mano_item_role_key_t key = {id, id_size, name, name_size};

        if (mano_item_location_at_role(&out->where, &key) != MANO_OK) {
            mano_item_definition_destroy(out);
            return MANO_ERR_ALLOC;
        }

        break;
    }

    case MANO_ITEM_LOCATION_PLAYER: {
        size_t uuid_size = 0U;
        size_t nick_size = 0U;
        size_t char_size = 0U;

        const char *uuid = mano_wire_text(
            record->player_uuid, sizeof(record->player_uuid), &uuid_size);

        const char *nick = mano_wire_text(record->nickname,
                                          sizeof(record->nickname), &nick_size);

        const char *character = mano_wire_text(
            record->character_name, sizeof(record->character_name), &char_size);

        mano_item_player_key_t who = {uuid,      uuid_size, nick,
                                      nick_size, character, char_size};

        if (mano_item_location_at_player(&out->where, &who) != MANO_OK) {
            mano_item_definition_destroy(out);
            return MANO_ERR_ALLOC;
        }

        break;
    }
    }

    if (out->name == NULL || out->description == NULL) {
        mano_item_definition_destroy(out);
        return MANO_ERR_ALLOC;
    }

    return MANO_OK;
}

mano_message_item_event_t
mano_item_event_message(const mano_item_action_event_t *event) {
    mano_message_item_event_t message;
    memset(&message, 0, sizeof(message));

    if (event == NULL) {
        return message;
    }

    message.actor = event->actor;
    message.item = event->item;
    message.target = event->target;
    message.scene = event->scene;
    message.image_size = event->image_size;
    message.kind = (uint8_t)event->kind;
    message.found = event->found ? 1U : 0U;
    message.has_image = event->has_image ? 1U : 0U;
    message.view = (uint8_t)event->view;

    const char *texts[5] = {event->item_name, event->item_description,
                            event->actor_name, event->target_name,
                            event->actor_nickname};

    char *fields[5] = {message.item_name, message.item_description,
                       message.actor_name, message.target_name,
                       message.actor_nickname};

    const size_t capacities[5] = {
        sizeof(message.item_name), sizeof(message.item_description),
        sizeof(message.actor_name), sizeof(message.target_name),
        sizeof(message.actor_nickname)};

    for (size_t index = 0U; index < 5U; ++index) {
        mano_wire_writer_t *writer =
            mano_wire_writer_create(fields[index], capacities[index]);

        if (writer != NULL) {
            mano_wire_writer_copy(writer, texts[index],
                                  texts[index] != NULL ? strlen(texts[index])
                                                       : 0U);

            mano_wire_writer_destroy(writer);
        }
    }

    if (event->has_image) {
        memcpy(message.image_hash, event->image_hash.bytes, MANO_HASH_SIZE);
    }

    return message;
}

mano_status_t mano_item_event_from(const mano_message_item_event_t *message,
                                   mano_item_action_event_t *out) {
    if (message == NULL || out == NULL || !mano_item_event_valid(message)) {
        return MANO_ERR_INVALID;
    }

    memset(out, 0, sizeof(*out));
    out->kind = (mano_item_action_kind_t)message->kind;
    out->view = (mano_item_action_view_t)message->view;
    out->actor = message->actor;
    out->item = message->item;
    out->target = message->target;
    out->scene = message->scene;
    out->image_size = message->image_size;
    out->found = message->found != 0U;
    out->has_image = message->has_image != 0U;

    out->item_name =
        copy_wire_text(message->item_name, sizeof(message->item_name));

    out->item_description = copy_wire_text(message->item_description,
                                           sizeof(message->item_description));

    out->actor_name =
        copy_wire_text(message->actor_name, sizeof(message->actor_name));

    out->target_name =
        copy_wire_text(message->target_name, sizeof(message->target_name));

    out->actor_nickname = copy_wire_text(message->actor_nickname,
                                         sizeof(message->actor_nickname));

    if (out->has_image) {
        memcpy(out->image_hash.bytes, message->image_hash, MANO_HASH_SIZE);
    }

    if (out->item_name == NULL || out->item_description == NULL ||
        out->actor_name == NULL || out->target_name == NULL ||
        out->actor_nickname == NULL) {
        mano_item_action_event_destroy(out);
        return MANO_ERR_ALLOC;
    }

    return MANO_OK;
}
