#ifndef MANO_GAME_NET_PROTOCOL_ITEM_H
#define MANO_GAME_NET_PROTOCOL_ITEM_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/item/item.h"
#include "manotete/game/net/protocol_core.h"
#include "manotete/game/net/protocol_item_types.h"

/// @return True when the record's location kind and image metadata are within
/// their protocol bounds.
bool mano_item_record_valid(const mano_message_item_record_t *record);

/// @return True when the action request names a known item action.
bool mano_item_action_request_valid(
    const mano_message_item_action_request_t *request);

/// @return True when the result flag, action and reason are within their
/// protocol bounds.
bool mano_item_result_valid(const mano_message_item_result_t *result);

/// @return True when the event's action kind, view and image metadata are
/// within their protocol bounds.
bool mano_item_event_valid(const mano_message_item_event_t *message);

/// Packs one shared item definition into its fixed record layout. The returned
/// record is a plain aggregate whose text fields are terminated and owned by
/// the value.
/// @param source Definition to pack; must not be NULL.
/// @return The packed record, zeroed on allocation failure.
mano_message_item_record_t
mano_item_record_message(const mano_item_definition_t *source);

/// Unpacks one fixed item record into the shared definition.
/// @param record Record to unpack; must not be NULL.
/// @return OK and an owned definition, or ERR_INVALID / ERR_ALLOC.
mano_status_t
mano_item_definition_from(const mano_message_item_record_t *record,
                          mano_item_definition_t *out);

/// Packs one action event into its fixed wire layout.
/// @param event Event to pack; must not be NULL.
/// @return The packed message, zeroed on allocation failure.
mano_message_item_event_t
mano_item_event_message(const mano_item_action_event_t *event);

/// Unpacks one wire event into the shared action event.
/// @param message Message to unpack; must not be NULL.
/// @param out Receives the owned event.
/// @return OK, ERR_INVALID, or ERR_ALLOC.
mano_status_t mano_item_event_from(const mano_message_item_event_t *message,
                                   mano_item_action_event_t *out);

#endif // MANO_GAME_NET_PROTOCOL_ITEM_H
