#ifndef MANOTETE_GAME_NET_SERVER_BOTS_H
#define MANOTETE_GAME_NET_SERVER_BOTS_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/online/chat.h"
#include "manotete/engine/online/chat_client.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/net/bot_brain.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/play/room.h"

namespace manotete::game::net {
struct server_state;

/// Computer players live in the id range between the ids the network hands to
/// real peers and the room-owned presences, so one list never mixes them.
inline constexpr std::uint32_t bot_player_id_base = 0x40000000U;

/// One conversation entry a bot keeps in its context; the room also sends it
/// to the admin windows, so every reader sees the same conversation.
struct bot_context_entry {
    bot_entry_kind kind = bot_entry_kind::Heard;
    std::string speaker;
    std::string text;
    std::uint32_t ordinal = 0;
};

/// The speaker and text of one entry as it is pushed; a struct so the two
/// views can never be handed over in each other's place.
struct bot_entry_speech {
    std::string_view speaker;
    std::string_view text;
};

/// The host-side byte budget of one bot's context. The provider transcript
/// already holds everything folded, so the room only needs the unfolded tail
/// the next fold still has to read plus a capped slice of the admin window's
/// history, never the whole conversation; the budget counts the entry object
/// plus its speaker and text bytes.
inline constexpr std::size_t bot_context_bytes = std::size_t{512} * 1024;

/// The ceiling one unfolded tail may reach. The fold budget above sizes the
/// host's copy, while a tail no call has folded yet becomes one promptable user
/// message, so it keeps a smaller bound of its own.
inline constexpr std::size_t bot_unfolded_bytes = bot_context_bytes / 4;

/// How many utterances one bot can owe silence to at once: preset voices
/// stream beside the synthesized queue, so more than one can play together.
inline constexpr std::size_t bot_voice_wait_limit = 4;

/// Where a heard utterance came from: which presence spoke and in which
/// scene. A struct so the id and the scene can never be passed swapped.
struct chat_source {
    std::uint32_t speaker_id = 0;
    std::optional<std::int32_t> scene;
};

/// One utterance whose audio must finish before a bot's next call may open;
/// the scene is the one the audio plays in, because its cooldown also delays
/// the answer the way the old estimate did.
struct bot_voice_wait {
    std::uint32_t utterance = 0;
    std::optional<std::int32_t> scene;
};

/// One character's data, its persona and the sprite files it references, as a
/// bot reads them from its character.json.
struct bot_character_data {
    play::character character;
    std::string persona;
    std::vector<std::string> sprite_rels;
};

/// One computer player the room hosts. It is a full member of the single
/// player list: it holds a slot of the room capacity and speaks through the
/// same moderation, cooldown and synthesis pipeline as everybody else, while
/// its brain runs on the host machine. Members are ordered by alignment, not
/// by concern, so the ownership boundary stays a rule and not a position:
/// the brain loop state (the chat client, the call bookkeeping, the context
/// and the message transcript) is touched only by the brain sources.
// NOLINTNEXTLINE(bugprone-exception-escape) -- MSVC deque proxy allocation
struct server_bot {
    /// The unique role this bot plays, or null for a shared role or a room
    /// without its own role list; the room's role history feeds the bot.
    std::optional<std::size_t> role_index;

    /// When the next call may fire; a speech trigger pulls it earlier than
    /// the heartbeat would, and a round whose tool calls include `do_nothing`
    /// pushes it to the no-op interval.
    std::uint64_t next_call_ticks = 0;

    std::uint64_t call_started_ticks = 0;
    std::size_t voice_wait_count = 0;

    /// The ring slot of the oldest voice wait; a push into a full table drops
    /// that oldest wait by advancing this head instead of shifting the rest.
    std::size_t voice_wait_head = 0;

    /// The latest tick the resolved waits themselves put off, without the
    /// answer jitter: the last resolution schedules the next call from here.
    std::uint64_t voice_wait_after_ticks = 0;

    /// The chat client the brain calls the model through; held by shared_ptr
    /// so a worker job can keep it alive past the bot leaving the room.
    std::shared_ptr<engine::online::chat_client> chat;

    /// The completion slot of the call in flight, written by the worker and
    /// polled by the server thread; shared with the submitted job, so a room
    /// torn down under a late write stays safe.
    std::shared_ptr<bot_call_result> pending;

    /// The character's expression names the room knows, so the brain can
    /// offer switching and the room can validate an index.
    std::vector<std::string> expressions;

    /// The conversation entries the room keeps for the admin window and the
    /// fold, ordered by `ordinal`; the situational prompts of past calls are
    /// entries like the replies they produced. The brain drops the oldest
    /// entries once they are folded into `messages`, so this is a retained
    /// window, not an unbounded copy of the conversation; it is a deque
    /// because that trim always runs from the front and must not move the
    /// entries the next fold still has to read.
    std::deque<bot_context_entry> context;

    /// The exact conversation the brain feeds the online model: the system
    /// prompt, the lines the bot heard, the situational prompts, the assistant
    /// replies and the tool results, kept in provider order so the provider
    /// can cache the prefix across calls.
    std::vector<engine::online::chat_message> messages;

    std::string character_id;
    std::string character_name;

    /// The persona text of the character, read from its character.json once
    /// the room holds the file; the brain embeds it in the system prompt.
    std::string persona;

    /// The map's background setup, copied from the room's map when the bot
    /// joins; the brain embeds it in the system prompt like the persona, and
    /// keeping a copy here lets the compression rebuild stay identical.
    std::string background;

    /// The bot's own note, kept through its `set_memo` tool: quoted into every
    /// situational prompt, so it is the one thing the model remembers that
    /// never depends on the transcript surviving a compression. Cleared by a
    /// call that carries no text, and capped by the brain before it lands here.
    std::string memo;

    /// The character parsed from its character.json, carrying the voice data
    /// the room's speech pipeline needs once the bot speaks.
    play::character character;

    /// The parse kept while the bot waits for its resources, dropped once it
    /// enters; a changed resource digest invalidates it.
    bot_character_data parsed;

    std::uint32_t player_id = 0;

    /// The peer whose machine provides the character's resources; zero when
    /// the room provides them itself, which covers host roles and a host
    /// added from its own library.
    std::uint32_t resource_peer = 0;

    bot_status status = bot_status::WaitingSync;

    /// The sticky delivery tone every later utterance is synthesized with,
    /// changed only by the tone tool and surviving across calls.
    data::tts_tone tone = data::tts_tone::Default;

    std::uint32_t next_ordinal = 1;

    /// The last model call's reported context occupancy and prompt cache
    /// share in thousandths; both stay zero until a call returns.
    std::uint32_t context_tokens = 0;

    std::uint32_t cache_permille = 0;

    /// How many compression calls in a row produced nothing usable; the second
    /// one drops the conversation, because a window that cannot be summarized
    /// would otherwise pay for another full-size prompt every heartbeat.
    std::uint32_t compression_failures = 0;

    /// The smallest context ordinal not yet copied into `messages`, so a line
    /// the bot heard enters the model's transcript exactly once.
    std::uint32_t folded_ordinal = 0;

    std::int32_t pending_move_scene = 0;

    /// The utterance the deferred move waits on, or zero when the reply
    /// published nothing and the move applies at once.
    std::uint32_t pending_move_utterance = 0;

    /// The utterances whose audio the bot still owes silence to before its
    /// next call opens; the real stream tracker resolves each one once its
    /// client-side playback drained, so a reply never talks over a voice.
    std::array<bot_voice_wait, bot_voice_wait_limit> voice_waits{};

    /// The presence the room lists, mirroring what a joined peer's info
    /// carries: the bot flag set, `joined` once entered, `in_game` while it
    /// plays.
    message_player info{};

    bool parsed_valid = false;
    bool call_running = false;

    /// The move the last reply asked for while its utterance was still
    /// speaking; the speech update applies it once that utterance's audio has
    /// really finished, so a move never cuts the reply off.
    bool pending_move = false;

    std::array<std::uint8_t, 3> color{};
    std::array<std::uint8_t, hash_size> parsed_hash{};
};

// ---- Membership, owned by the bot membership sources. ----

/// Adds one computer player from an admin's request and refuses with the
/// given reason when the room cannot host it; the character claim mirrors a
/// joining player's claim, and `resource_peer` is the admin that asked.
void bot_add(server_state &state, const message_claim &claim,
             std::uint32_t admin_peer);

/// Removes one computer player, the way a kick does, and releases a unique
/// role it was holding.
void bot_remove(server_state &state, std::uint32_t player_id);

/// The ids of the computer players that can never finish syncing because the
/// peer providing their character left. Only a bot still in `WaitingSync`
/// depends on that provider; one that already joined holds everything it
/// needs.
std::vector<std::uint32_t> orphaned_bot_ids(const std::vector<server_bot> &bots,
                                            std::uint32_t provider_peer);

/// Merges every bot into the room's player array of one room state.
void bot_fill_room(const server_state &state, message_room_state &room);

server_bot *bot_find(server_state &state, std::uint32_t player_id);

void bot_announce(server_state &state, const server_bot &bot);

/// Appends one entry to a bot's context and forwards it to the admin
/// windows; notice texts carry a localization key.
void bot_push_entry(server_state &state, server_bot &bot, bot_entry_kind kind,
                    const bot_entry_speech &speech);

/// Sends the whole bot list to one admin window that just asked for it.
void bot_announce_list(server_state &state, std::uint32_t to_peer);

/// Sends `count` conversation entries older than `before_ordinal` of one
/// bot, oldest first, to one admin window. The room may have trimmed the
/// oldest folded entries, so a range below the retained window yields an
/// empty page instead of replaying lines the window already has.
void bot_send_history(server_state &state, std::uint32_t to_peer,
                      const message_bot_request &request);

/// Advances the bots: admits them once their resources arrive, drives the
/// brains and keeps the rooms they hold in step.
void bot_update(server_state &state);

/// Lets every bot that can hear an accepted utterance keep it in context and,
/// where the room's rules allow it, schedules an earlier call; bots standing
/// in the speaker's scene answer one utterance one at a time, and the speaker
/// itself schedules its own next round from its own utterance, so a longer
/// thought continues over consecutive one-sentence replies. A scheduled
/// answer waits for the utterance's real audio to drain, tracked through its
/// `utterance`; zero means the pipeline published no voice and the answer
/// follows the old immediate path. The heartbeat reset in the brain update
/// deliberately runs before the finish that reaches here, so that
/// self-scheduling can only shorten the fresh heartbeat.
void bot_hear_chat(server_state &state, const chat_source &source,
                   std::string_view speaker_name, std::string_view text,
                   std::uint32_t utterance);

/// Feeds one host-wide broadcast to every bot in the room the way a heard
/// utterance is kept, and lets one bot per scene answer it; a broadcast has
/// no speaker and no scene, so every standing bot hears it no matter where
/// it stands, and the answering bot's call is scheduled only after the
/// cooldown the broadcast opened.
void bot_hear_broadcast(server_state &state, std::string_view text);

/// Keeps one script line in every standing bot's context as a heard line,
/// because a playback hides the room's own dialogue but the story is still what
/// happens; the bots stay silent while it runs.
void bot_hear_script_line(server_state &state, std::string_view name,
                          std::string_view text);

/// Lets every bot's heartbeat continue after a playback, so the room does not
/// get a burst of calls the moment the script ends.
void bot_resume_script(server_state &state);

/// Keeps one room event the bot did not hear but would see: a player or bot
/// moving between scenes, entering the room or leaving it. Bots standing in
/// the scene the mover left or entered keep the move; a join or a leave is
/// room-wide knowledge, so every standing bot keeps it.
void bot_observe_move(server_state &state, std::uint32_t mover_id,
                      std::string_view mover_name, std::int32_t from_scene,
                      std::int32_t to_scene);

/// Keeps one player joining the room in every standing bot's context; the
/// joining bot stays out through `exclude_id`, which names nobody when a
/// peer enters.
void bot_observe_join(server_state &state, std::string_view name,
                      std::uint32_t exclude_id = 0);

/// Keeps one player leaving the room in every standing bot's context; the
/// leaving bot stays out through `exclude_id`, which names nobody when a
/// peer leaves.
void bot_observe_leave(server_state &state, std::string_view name,
                       std::uint32_t exclude_id = 0);

/// Whether a voice from `from` reaches `to`, the same positional rule the room
/// applies when it shows an utterance: the same scene always hears one, a
/// floor blocks it completely and the scene positions decide the rest.
bool bot_scenes_audible(const data::map &map, std::int32_t from,
                        std::int32_t to);

/// Whether a bot in this status stands in the room and may act on it: a bot
/// that entered counts in both `Joined` and `Thinking`, because the finish of
/// its brain call applies the reply, the moves and the expressions while the
/// status still reads `Thinking`; `WaitingSync` has not entered yet and
/// `Removed` has left.
bool bot_in_room(bot_status status);

/// What one attempt to deliver a bot's utterance ended as, so the caller can
/// roll back a reply the pipeline refused instead of guessing from a bool.
enum class bot_speak_outcome : std::uint8_t {
    Delivered = 0,
    NotPerceived,
    Cooldown,
    Blocked,
};

/// The character preset at `index`, or null when the bot's character holds no
/// such preset. The reply's own rendering and the utterance resolve through
/// here so the line the admin reads and the line the room hears stay the same
/// text.
const play::preset *bot_preset(const server_bot &bot,
                               std::optional<std::size_t> index);

/// Sends one bot's speech through the room's chat pipeline in the tone it
/// currently carries; when the scene is still cooling down the text is
/// dropped without telling the bot, and when nobody can perceive the
/// utterance it is refused with a notice. Reports how the pipeline treated
/// the utterance, and hands the published utterance id back through
/// `published_utterance` (zero when nothing was published) so the caller can
/// wait on the real audio.
///
/// `preset_index` names one of the character's own preset lines, and the room
/// then speaks that preset's text instead of `text`, exactly as it honors a
/// person's preset utterance: the preset's recorded voice plays directly when
/// it has one, so the line is never synthesized, translated or marked as
/// generated, and a preset without a voice goes through the ordinary synthesis
/// path. A line that is not valid UTF-8 is refused outright and a longer one
/// loses its tail at a code-point boundary, because the chat field is
/// fixed-length.
bot_speak_outcome bot_speak(server_state &state, server_bot &bot,
                            std::string_view text,
                            std::uint32_t *published_utterance = nullptr,
                            std::optional<std::size_t> preset_index = {});

/// Applies one bot's deferred room actions on the server tick: the waits on
/// the audio the bot owes silence to resolve once their streams drained and
/// reschedule the next call from there, and the move a reply asked for
/// applies once its utterance's audio has really finished playing.
void bot_speech_update(server_state &state, server_bot &bot);

/// Moves a bot to one scene after validating adjacency the way a peer's move
/// is validated.
void bot_move(server_state &state, server_bot &bot, std::int32_t scene);

/// Switches a bot's expression after validating the index.
void bot_set_expression(server_state &state, server_bot &bot,
                        std::uint32_t index);

/// Whether at least one listener standing in one of `listener_scenes` can
/// perceive an utterance from `scene`: listeners in the speaker's own scene
/// always read it, while never-synthesized speech reaches nobody elsewhere and
/// synthesized speech reaches the other scenes the room's voice rule lets
/// through. A missing map therefore keeps the same-scene rule.
bool bot_utterance_perceived(
    const data::map *map, std::int32_t scene,
    const std::vector<std::optional<std::int32_t>> &listener_scenes,
    bool synthesis);

// ---- Brain, owned by the brain sources. ----

/// Rebuilds one bot's brain after its character data arrived, so the persona,
/// the expression list and a held role's history are known before the first
/// call.
void bot_brain_prepare(server_bot &bot);

/// Drives one bot's brain on the server thread: starts a model call when its
/// schedule is due, collects a finished call, keeps the statistics current
/// and applies the actions the tools asked for.
void bot_brain_update(server_state &state, server_bot &bot);

/// Shuts one bot's brain down before the bot leaves the room.
void bot_brain_detach(server_bot &bot);
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_SERVER_BOTS_H
