#ifndef MANOTETE_GAME_NET_SERVER_BOTS_H
#define MANOTETE_GAME_NET_SERVER_BOTS_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "manotete/engine/core/bytes.h"
#include "manotete/engine/core/task_pool.h"
#include "manotete/engine/online/chat.h"
#include "manotete/engine/online/chat_client.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/net/boot_digests.h"
#include "manotete/game/net/bot_brain.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/protocol_wire.h"
#include "manotete/game/net/script_host.h"
#include "manotete/game/net/server_limits.h"
#include "manotete/game/net/server_types.h"
#include "manotete/game/net/session.h"
#include "manotete/game/play/room.h"

namespace manotete::game::net {
class server_state;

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

    /// The tick this computer player may search for an item again from; it
    /// obeys the same per-player cooldown a person does, and a search inside
    /// it is refused without touching the item state.
    std::uint64_t item_search_ready_ms = 0;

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

    /// The server-owned identity of this computer player, used wherever a
    /// person's persistent UUID would appear in an item location.
    std::string player_uuid;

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

/// What one attempt to deliver a bot's utterance ended as, so the caller can
/// roll back a reply the pipeline refused instead of guessing from a bool.
enum class bot_speak_outcome : std::uint8_t {
    Delivered = 0,
    NotPerceived,
    Cooldown,
    Blocked,
};

/// The ids of the computer players that can never finish syncing because the
/// peer providing their character left. Only a bot still in `WaitingSync`
/// depends on that provider; one that already joined holds everything it
/// needs.
/// @throws std::bad_alloc when collecting the ids allocates.
std::vector<std::uint32_t> orphaned_bot_ids(const std::vector<server_bot> &bots,
                                            std::uint32_t provider_peer);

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

/// Whether at least one listener standing in one of `listener_scenes` can
/// perceive an utterance from `scene`: listeners in the speaker's own scene
/// always read it, while never-synthesized speech reaches nobody elsewhere and
/// synthesized speech reaches the other scenes the room's voice rule lets
/// through. A missing map therefore keeps the same-scene rule.
bool bot_utterance_perceived(
    const data::map *map, std::int32_t scene,
    const std::vector<std::optional<std::int32_t>> &listener_scenes,
    bool synthesis);

// ---- Bot membership and speech helpers, shared by the bot sources. ----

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
/// @throws std::bad_alloc when collecting the presences allocates.
std::vector<bot_presence> bot_presences(const std::vector<server_peer> &peers,
                                        const std::vector<server_bot> &bots,
                                        const std::vector<server_role> &roles,
                                        const server_state *state = nullptr,
                                        std::uint32_t exclude_id = 0);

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

// ---- Brain, owned by the brain sources. ----

/// Rebuilds one bot's brain after its character data arrived, so the persona,
/// the expression list and a held role's history are known before the first
/// call.

/// The computer players and their model calls of a serving room.
class server_bots {
  public:
    server_bots();
    ~server_bots();
    server_bots(const server_bots &) = delete;
    server_bots &operator=(const server_bots &) = delete;
    server_bots(server_bots &&) = delete;
    server_bots &operator=(server_bots &&) = delete;

    std::vector<server_bot> &bots();
    [[nodiscard]] const std::vector<server_bot> &bots() const;

    std::uint32_t &next_bot_id();
    [[nodiscard]] const std::uint32_t &next_bot_id() const;

    /// The online chat model the room's brains call; empty when the room runs
    /// without computer players.
    std::string &bots_provider();

    [[nodiscard]] const std::string &bots_provider() const;

    std::string &bots_model();
    [[nodiscard]] const std::string &bots_model() const;

    std::string &bots_key();
    [[nodiscard]] const std::string &bots_key() const;

    /// One worker pool for the bots' model calls; the brains submit and poll
    /// their own completion slots.
    std::unique_ptr<engine::core::task_pool> &bot_tasks();

    [[nodiscard]] const std::unique_ptr<engine::core::task_pool> &
    bot_tasks() const;

    /// Bot-published host files hashed on a worker; the server thread registers
    /// them in batch order before the next admission pass.
    std::mutex &bot_publish_mutex();

    [[nodiscard]] const std::mutex &bot_publish_mutex() const;

    std::deque<bot_publish_batch> &bot_publish_done();
    [[nodiscard]] const std::deque<bot_publish_batch> &bot_publish_done() const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_SERVER_BOTS_H
