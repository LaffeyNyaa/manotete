#pragma once

#include <cstdint>
#include <string>
#include <vector>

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

/** One presence a bot can tell stands somewhere: where it stands, the name it
    is prompted under, the gender that name annotates, and whether somebody
    behind it can perceive what the bot says. A room-owned role nobody holds
    keeps a visible presence but no listener, so it stands in a scene without
    perceiving. */
struct bot_presence {
    std::int32_t scene = -1;
    std::string name;
    data::gender_kind gender = data::gender_kind::Other;
    bool perceives = false;
};

/** Every presence a bot can tell is standing: peers that entered the room and
    stand in a scene, the room's own bots, and the visible placeholders of
    unclaimed unique roles. An observer only watches and a peer still outside
    the room holds no scene, so neither is a presence; `exclude_id` leaves the
    speaking bot itself out, and a role with no name adds nothing. Peer and
    library-role genders come from `state`, so a null state falls back to
    `other` for both. */
std::vector<bot_presence> bot_presences(const std::vector<server_peer> &peers,
                                        const std::vector<server_bot> &bots,
                                        const std::vector<server_role> &roles,
                                        const server_state *state = nullptr,
                                        std::uint32_t exclude_id = 0);

/** Whether the room will synthesize one of this bot's utterances, by the same
    rule its chat pipeline applies: synthesis on, a voice worker present and a
    usable voice source for the bot's character under the room's backend. */
bool bot_speech_synthesized(const server_state &state, const server_bot &bot);

} // namespace mano::game::net
