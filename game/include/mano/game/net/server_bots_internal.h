#pragma once

#include <string>

#include "mano/game/net/server.h"

/** Helpers the bot membership and speech sources share. The room keeps one
    source file per responsibility, so what both halves need stays declared
    here even though only the server calls them. */
namespace mano::game::net {

/** The nickname a bot is listed under, which prefixes the localized bots label
    so a room list never mixes a computer player up with a person. */
std::string bot_display_name(const server_bot &bot);

/** Keeps the presence of a role a bot plays where the bot stands, so the
    presence resumes there when the bot lets go. */
void bot_mirror_role(server_state &state, const server_bot &bot);

/** The host library's character with the given id, or nullptr. */
const data::character *library_character_find(const server_state &state,
                                              const std::string &character_id);

} // namespace mano::game::net
