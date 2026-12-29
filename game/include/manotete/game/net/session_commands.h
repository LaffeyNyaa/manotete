#ifndef MANO_GAME_NET_SESSION_COMMANDS_H
#define MANO_GAME_NET_SESSION_COMMANDS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/game/data/model_types.h"
#include "manotete/game/data/tone.h"
#include "manotete/game/item/item_types.h"
#include "manotete/game/net/session.h"

/// Sends one chat packet for `text` with `tone`, guarded by the send cooldown.
void mano_session_commands_send_chat(mano_session_t *session, const char *text,
                                     size_t text_size, mano_tts_tone_t tone);

/// @return Milliseconds left before the next chat may be sent.
uint32_t mano_session_commands_cooldown(const mano_session_t *session,
                                        uint64_t now_ms);

void mano_session_commands_send_move(mano_session_t *session, int32_t scene);

void mano_session_commands_send_teleport(mano_session_t *session,
                                         uint32_t target);

void mano_session_commands_send_stand(mano_session_t *session, uint32_t target);

void mano_session_commands_send_expression(mano_session_t *session,
                                           uint32_t index);

void mano_session_commands_send_admin_login(mano_session_t *session,
                                            const char *password,
                                            size_t password_size);

void mano_session_commands_send_kick(mano_session_t *session, uint32_t target);

/// Queues a chat for the next frame if the cooldown has elapsed.
void mano_session_commands_submit_chat(mano_session_t *session,
                                       const char *text, size_t text_size,
                                       mano_tts_tone_t tone);

/// Sends a pending item action or admin command when connected.
void mano_session_commands_submit_item_action(mano_session_t *session,
                                              mano_item_action_kind_t kind,
                                              uint32_t item, uint32_t target);

void mano_session_commands_submit_item_create(
    mano_session_t *session, const mano_item_definition_t *entry);

void mano_session_commands_submit_item_update(
    mano_session_t *session, const mano_item_definition_t *entry);

void mano_session_commands_submit_item_delete(mano_session_t *session,
                                              uint32_t id);

#endif // MANO_GAME_NET_SESSION_COMMANDS_H
