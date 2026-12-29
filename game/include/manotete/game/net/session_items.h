#ifndef MANO_GAME_NET_SESSION_ITEMS_H
#define MANO_GAME_NET_SESSION_ITEMS_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/game/item/item_types.h"
#include "manotete/game/net/protocol_item_types.h"
#include "manotete/game/net/session.h"

/// Applies a decoded item list packet to the room model.
void mano_session_items_apply_list(mano_session_t *session, const void *data,
                                   size_t size);

/// Applies an item delete packet.
void mano_session_items_apply_delete(mano_session_t *session,
                                     const mano_message_item_delete_t *remove);

/// Applies an admin action result packet.
void mano_session_items_apply_result(mano_session_t *session,
                                     const mano_message_item_result_t *result);

/// Applies an item event packet to the room's display and history.
void mano_session_items_apply_event(mano_session_t *session,
                                    const mano_message_item_event_t *event);

/// Requests the committed item list from the room once after entering.
void mano_session_items_request_list(mano_session_t *session);

/// Confirms a pending two-phase item edit, or broadcasts a completed draft.
void mano_session_items_confirm_pending(mano_session_t *session);

/// Sends an item action to the room.
void mano_session_items_submit_action(mano_session_t *session,
                                      mano_item_action_kind_t kind,
                                      uint32_t item, uint32_t target);

/// Encodes and sends one item definition for create or update.
void mano_session_items_send_definition(mano_session_t *session,
                                        const mano_item_definition_t *entry,
                                        bool create);

/// Encodes and sends an item image upload offer for `source_path`.
void mano_session_items_submit_image(mano_session_t *session,
                                     const char *source_path,
                                     size_t source_path_size);

/// Advances item image worker jobs and records the newest result.
void mano_session_items_pump_images(mano_session_t *session);

#endif // MANO_GAME_NET_SESSION_ITEMS_H
