#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include "mano/game/net/server.h"

/** Message handlers and helpers shared by the server's translation units. The
    room keeps one source file per message group, so the group entry points stay
    declared here even though only the server calls them. */
namespace mano::game::net::server_detail {

void handle_hello(server_state &state, server_peer &peer,
                  const message_hello &hello);

void handle_join(server_state &state, server_peer &peer);

void handle_enter(server_state &state, server_peer &peer,
                  const message_claim &claim);

void handle_offer(server_state &state, server_peer &peer,
                  const message_upload_offer &offer);

void handle_chat(server_state &state, server_peer &peer,
                 const message_chat &chat);

void handle_move(server_state &state, server_peer &peer,
                 const message_move &move);

void handle_teleport(server_state &state, server_peer &peer,
                     const message_teleport &teleport);

void handle_stand(server_state &state, server_peer &peer,
                  const message_stand &stand);

void handle_expression(server_state &state, server_peer &peer,
                       const message_expression &expression);

void handle_admin_login(server_state &state, server_peer &peer,
                        const message_admin_login &login);

void handle_kick(server_state &state, server_peer &peer,
                 const message_kick &kick);

void handle_pong(server_state &state, server_peer &peer,
                 const message_ping &pong);

/** Refuses a peer and drops it once the reason has had time to arrive. */
void reject_peer(server_state &state, server_peer &peer,
                 std::string_view reason);

/** Queues an accepted utterance for translation and synthesis. */
void synthesize(session &session_data, std::uint32_t speaker,
                std::int32_t scene, const std::string &text,
                const session_character &character_data);

/** The wire flag of a stage the room serves online. */
std::uint8_t online_flag(bool enabled, bool online);

} // namespace mano::game::net::server_detail
