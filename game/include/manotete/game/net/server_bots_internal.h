#ifndef MANOTETE_GAME_NET_SERVER_BOTS_INTERNAL_H
#define MANOTETE_GAME_NET_SERVER_BOTS_INTERNAL_H

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/game/net/bot_brain.h"
#include "manotete/game/net/server.h"

/// Helpers the bot membership and speech sources share. The room keeps one
/// source file per responsibility, so what both halves need stays declared
/// here even though only the server calls them.
namespace manotete::game::net {
/// The i18n keys of the notices pushed into a bot's own context when its
/// utterance reaches the room under a refusal, so the three sources agree on
/// one identity for each notice instead of repeating the bare key.
inline constexpr std::string_view bots_notice_nobody = "botsNoticeNobody";

inline constexpr std::string_view bots_notice_refused = "botsNoticeRefused";

inline constexpr std::string_view bots_notice_compressed =
    "botsNoticeCompressed";

/// The nickname a bot is listed under, which prefixes the localized bots label
/// so a room list never mixes a computer player up with a person.
std::string bot_display_name(const server_bot &bot);

/// Keeps the presence of a role a bot plays where the bot stands, so the
/// presence resumes there when the bot lets go.
void bot_mirror_role(server_state &state, const server_bot &bot);

/// The host library's character with the given id, or nullptr.
const data::character *library_character_find(const server_state &state,
                                              std::string_view character_id);

/// Enters a bot once the room holds its whole character; returns false while
/// anything the character references is still missing.
bool bot_enter(server_state &state, server_bot &bot);

/// Re-resolves a joined bot's voice sample and preset recording paths from the
/// room's own catalog, the way the client's loader retries each frame: a
/// recording that reached the room only after the bot entered still finds its
/// way to the speech pipeline instead of leaving the utterance forever
/// unvoiced.
void bot_resolve_media_paths(server_state &state, server_bot &bot);

/// Copies a bot's identity into the wire presence the room lists it under.
void bot_refresh_identity(server_bot &bot);

/// Publishes one host-library character under the room's own ownership, for a
/// bot the host added from a library it also serves. The files are read and
/// hashed on a worker, then registered in batch order.
void bot_publish_character(server_state &state, std::string_view character_id);

/// Registers the host-library files a worker hashed for a bot, in the order the
/// batch queued them; the character.json gates the rest.
void collect_bot_publishes(server_state &state);

/// Binds a room-provided role to a bot and hands over the role's history.
void bot_take_role(server_state &state, server_bot &bot, server_role &role);

/// The unique role a bot is playing, or nullptr when it holds none.
server_role *bot_held_role(server_state &state, const server_bot &bot);

/// The preset names the character owns, in the order the server holds them: the
/// same list both the offered tool and the accepted call read, so a name the
/// model was shown is always a name the room can resolve back to its recorded
/// line.
std::vector<std::string> bot_preset_names(const server_bot &bot);

/// The wire statistics of one bot, as the admin windows' list shows them.
message_bot_state bot_state_of(const server_bot &bot);

/// One presence a bot can tell stands somewhere: where it stands, the name it
/// is prompted under, the gender that name annotates, and whether somebody
/// behind it can perceive what the bot says. A room-owned role nobody holds
/// keeps a visible presence but no listener, so it stands in a scene without
/// perceiving.
struct bot_presence {
    std::optional<std::int32_t> scene;
    std::string name;
    data::gender_kind gender = data::gender_kind::Other;
    bool perceives = false;
};

/// Every presence a bot can tell is standing: peers that entered the room and
/// stand in a scene, the room's own bots, and the visible placeholders of
/// unclaimed unique roles. An observer only watches and a peer still outside
/// the room holds no scene, so neither is a presence; `exclude_id` leaves the
/// speaking bot itself out, and a role with no name adds nothing. Peer and
/// library-role genders come from `state`, so a null state falls back to
/// `other` for both.
std::vector<bot_presence> bot_presences(const std::vector<server_peer> &peers,
                                        const std::vector<server_bot> &bots,
                                        const std::vector<server_role> &roles,
                                        const server_state *state = nullptr,
                                        std::uint32_t exclude_id = 0);

/// Whether the room will synthesize one of this bot's utterances, by the same
/// rule its chat pipeline applies: synthesis on, a voice worker present and a
/// usable voice source for the bot's character under the room's backend.
bool bot_speech_synthesized(const server_state &state, const server_bot &bot);

/// Drops the audio waits and the deferred move one bot holds, because a fresh
/// brain, a finished call or a departure makes waits on old streams unable to
/// complete on time; a move the caller still wants must be re-asked for.
void bot_reset_voice_wait(server_bot &bot);

/// Keeps the unfolded tail one call would bundle within its own ceiling,
/// without ever throwing a line away that the model has not read yet: the tail
/// is folded into the transcript first, so the lines stay in the conversation
/// and the 100K compression can still summarize them, and only the folded
/// entries the transcript already holds get dropped. A script playback pushes a
/// line per beat and makes no call, so the fold that normally trims the context
/// never runs meanwhile, and a long story would otherwise grow the host's copy
/// without bound. A tail that ends inside a reply's own tool traffic is left
/// alone, because a fold there would splice a user message between an assistant
/// call and its tool results.
void bot_cap_unfolded(server_bot &bot);

/// What one bot reply may actually say: `text` is the line the room broadcasts
/// and the transcript records, empty when nothing may be spoken at all, and
/// `preset_index` names the character preset that line came from, or nothing
/// for a line the model wrote. A preset the reply chose replaces the model's
/// own text the way a person's preset utterance carries its own line, and a
/// body that is not valid UTF-8 never reaches the room, because the
/// fixed-length chat field would hand every client a split code point; that
/// refusal is logged.
struct bot_reply_speech {
    std::string text;
    std::optional<std::size_t> preset_index;
};

/// Decides the utterance one finished reply owes the room, before any of its
/// messages or entries are written, so the transcript keeps exactly what was
/// broadcast instead of what the model merely wrote.
bot_reply_speech bot_reply_speech_resolve(const server_bot &bot,
                                          const bot_action &action,
                                          std::string_view body);
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_SERVER_BOTS_INTERNAL_H
