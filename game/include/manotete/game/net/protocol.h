#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string_view>

namespace manotete::game::net {

inline constexpr std::uint32_t protocol_version = 17u;
inline constexpr std::size_t max_players = 32;
inline constexpr std::size_t max_roles = max_players;
inline constexpr std::size_t name_capacity = 64;
inline constexpr std::size_t game_version_capacity = 32;
inline constexpr std::size_t id_capacity = 64;
inline constexpr std::size_t rel_capacity = 512;
inline constexpr std::size_t chat_capacity = 512;
inline constexpr std::size_t password_capacity = 64;
inline constexpr std::size_t reason_capacity = 128;
inline constexpr std::size_t hash_size = 32;
inline constexpr std::size_t hash_hex_size = 65;
inline constexpr std::size_t chunk_size = 16384;
inline constexpr std::uint32_t max_transfer_chunks = 4096u;

/** How many resources one peer may have in flight at once, so a small
    metadata file never waits behind a large scene and a slow read of one file
    cannot idle the whole sync. */
inline constexpr std::uint32_t max_parallel_transfers = 4u;

inline constexpr std::uint64_t max_offer_bytes =
    static_cast<std::uint64_t>(chunk_size) * max_transfer_chunks;

/** How many wire chunks a file of `total_size` bytes occupies. */
inline std::uint32_t chunk_count_of(std::uint64_t total_size) {
    return static_cast<std::uint32_t>((total_size + chunk_size - 1) /
                                      chunk_size);
}

inline constexpr std::size_t max_scenes = 128;

/** Ordinal in the room's global playlist; the maximum value means no track. */
inline constexpr std::uint32_t no_music_index =
    std::numeric_limits<std::uint32_t>::max();

enum class msg {
    Hello = 1,
    Welcome,
    Reject,
    RoomState,
    CatalogEntry,
    CatalogEnd,
    CatalogRemove,
    UploadOffer,
    UploadEnd,
    UploadRequest,
    UploadDone,
    ResourceNeed,
    ResourcePart,
    ResourceReady,
    CatalogState,
    Enter,
    Ready,
    EnterAccepted,
    Chat,
    Voice,
    Cooldown,
    Move,
    Teleport,
    Stand,
    Expression,
    AdminLogin,
    AdminResult,
    Kick,
    Kicked,
    Ping,
    Pong,
    Roles,
    RoleDenied,
    RoleHistory,
    VoiceStatus,
    ChatRejected,
    WaitStatus,
    GlobalMusic,
    Join,
    RoomClosed,
    BotAdd,
    BotListRequest,
    BotHistoryRequest,
    BotList,
    BotState,
    BotEntry,
    BotResult,
    Broadcast,
    ScriptState,
    ScriptLine,
    Query = 51,
    QueryReply = 52,
};

enum class resource_kind {
    CharacterJson = 0,
    CharacterSprite,
    CharacterVoice,
    MapJson,
    MapThumbnail,
    MapScene,
    MapMusic,
    CharacterPresetVoice,
    ScriptJson,
    ScriptVoice,
};

/** Speaking characters one script line can stand on stage. */
inline constexpr std::size_t max_script_actors = 3;

/** The stage a room reports for one utterance after the text is broadcast. */
enum class voice_status_phase { Clear = 0, Translating, Synthesizing };

/** Why the host holds a client on the loading screen before letting it in.
    `None` means the client may enter as soon as the room allows it. */
enum class accept_wait {
    None = 0,
    Ready,
    Resources,
    Uploads,
    VoiceRole,
    VoicePrint,
};

/** Wire structs keep fixed arrays and explicit padding so their byte layout
    stays stable across the network. `resource_owner` is the peer whose machine
    provides this player's character resources; it is not always the player's
    own peer id. `virtual_role` marks a room-owned presence no player plays.
    `observer` marks a peer that watches without playing a character and is
    invisible to everyone else. `joined` marks a player who entered the room
    through the join screen, so a peer still browsing the role cards is not
    counted as a member. */
struct message_player {
    std::uint32_t id;
    std::uint32_t resource_owner;
    std::uint32_t stand;
    std::uint32_t expression;
    std::int32_t scene;
    std::uint16_t ping;
    std::uint8_t in_game;
    std::uint8_t joined = 0;
    std::uint8_t synced;
    char nickname[name_capacity];
    char character_id[id_capacity];
    char character_name[name_capacity];
    std::uint8_t color[3];
    std::uint8_t virtual_role;
    std::uint8_t observer;
    std::uint8_t bot;
    std::uint8_t padding[1];
};

static_assert(sizeof(message_player) == 224);

/** A connecting client carries no character; roles are claimed later. The
    game version travels with the protocol number so a build can reject a peer
    whose protocol happens to match but whose build does not. */
struct message_hello {
    std::uint32_t version;
    char nickname[name_capacity];
    char game_version[game_version_capacity];
    std::uint8_t padding[4];
};

static_assert(sizeof(message_hello) == 104);

/** The role a client claims, sent with `msg::Enter`. */
struct message_claim {
    char character_id[id_capacity];
    char character_name[name_capacity];
    std::uint8_t color[3];
    std::uint8_t padding[1];
};

static_assert(sizeof(message_claim) == 132);

/** `host_characters` tells the client the room supplies its own role list.
    `voice_online` reports the speech stage and `mt_online` the translation
    stage; each is set only where that stage is enabled and served online.
    `bots_enabled` reports that the room was created with computer players
    allowed, so an admin may open their window and add them. */
struct message_welcome {
    std::uint32_t player_id;
    std::uint32_t capacity;
    std::uint8_t voice_synthesis;
    std::uint8_t voice_translation;
    std::uint8_t has_thumbnail;
    std::uint8_t host_characters;
    std::uint8_t thumbnail[hash_size];
    char room_name[name_capacity];
    char map_id[id_capacity];
    char map_name[name_capacity];
    std::uint8_t voice_online;
    std::uint8_t mt_online;
    std::uint8_t bots_enabled;
    std::uint8_t padding[1];
};

static_assert(sizeof(message_welcome) == 240);

struct message_reject {
    char reason[reason_capacity];
};

static_assert(sizeof(message_reject) == 128);

/** `voice_online` reports the speech stage and `mt_online` the translation
    stage of the room; `voice_fish` reports that an online speech stage is
    served by Fish, whose characters may synthesize from a reference id instead
    of an imported sample; `voice_tone` reports that the served speech model
    accepts a delivery prompt. */
struct message_room_state {
    char room_name[name_capacity];
    char map_id[id_capacity];
    char map_name[name_capacity];
    std::uint32_t capacity;
    std::uint32_t count;
    std::uint8_t voice_synthesis;
    std::uint8_t voice_translation;
    std::uint8_t padding[2];
    message_player players[max_players];
    std::uint8_t voice_online;
    std::uint8_t mt_online;
    std::uint8_t voice_fish;
    std::uint8_t voice_tone;
    std::uint32_t global_music_index;
};

static_assert(sizeof(message_room_state) == 7380);

/** One resource the room knows. `available` reports whether the room's server
    already holds the bytes, so a client only asks for what can be served and
    never polls a resource that is still being uploaded. */
struct message_catalog_entry {
    std::uint8_t hash[hash_size];
    std::uint32_t size;
    std::uint32_t owner;
    std::uint8_t kind;
    std::uint8_t available;
    std::uint8_t padding[2];
    char rel[rel_capacity];
};

static_assert(sizeof(message_catalog_entry) == 556);

/** The catalog end marker only terminates the entry stream, so `count` stays on
    the wire as reserved and the message layout needs no protocol bump. */
struct message_catalog_end {
    std::uint32_t count;
};

static_assert(sizeof(message_catalog_end) == 4);

struct message_catalog_remove {
    std::uint32_t owner;
};

static_assert(sizeof(message_catalog_remove) == 4);

struct message_upload_offer {
    std::uint8_t hash[hash_size];
    std::uint32_t size;
    std::uint32_t owner;
    std::uint8_t kind;
    std::uint8_t padding[3];
    char rel[rel_capacity];
};

static_assert(sizeof(message_upload_offer) == 556);

/** The upload end marker only signals that every offer was sent, so `count`
    stays on the wire as reserved and the message layout needs no protocol
    bump. */
struct message_upload_end {
    std::uint32_t count;
};

static_assert(sizeof(message_upload_end) == 4);

struct message_upload_request {
    std::uint8_t hash[hash_size];
};

static_assert(sizeof(message_upload_request) == 32);

/** The upload done marker carries no data; its field stays on the wire as
    reserved so the message keeps its fixed layout. */
struct message_upload_done {
    std::uint32_t unused;
};

static_assert(sizeof(message_upload_done) == 4);

struct message_resource_need {
    std::uint8_t hash[hash_size];
};

static_assert(sizeof(message_resource_need) == 32);

struct message_resource_part {
    std::uint8_t hash[hash_size];
    std::uint32_t chunk_index;
    std::uint32_t chunk_count;
    std::uint32_t total_size;
    std::uint16_t bytes;
    std::uint16_t padding;
};

static_assert(sizeof(message_resource_part) == 48);

struct message_catalog_state {
    std::uint32_t missing;
};

static_assert(sizeof(message_catalog_state) == 4);

/** Announced when the room's server finished receiving one catalogued resource,
    so its owner does not have to poll every resource it knows about. */
struct message_resource_ready {
    std::uint8_t hash[hash_size];
};

static_assert(sizeof(message_resource_ready) == 32);

struct message_enter_accepted {
    std::int32_t scene;
    std::uint32_t player_id;
};

static_assert(sizeof(message_enter_accepted) == 8);

/** The explicit reason one client still waits for entry, plus the player whose
    progress blocks it and how many resources that player still misses. */
struct message_wait_status {
    std::uint32_t reason;
    std::uint32_t player;
    std::uint32_t missing;
    std::uint8_t padding[4];
};

static_assert(sizeof(message_wait_status) == 16);

/** Authoritative global playlist ordinal published by the host. The reserved
    word keeps the message fixed length for future flags. */
struct message_global_music {
    std::uint32_t index;
    std::uint32_t reserved;
};

static_assert(sizeof(message_global_music) == 8);

struct message_chat {
    std::uint32_t speaker;

    /** The utterance the room queued for this text, or zero when it was never
        synthesized; clients use it to replay the voice from their own cache. */
    std::uint32_t utterance;

    char text[chat_capacity];

    /** The expressive delivery the speaker picked; only the host reads it, as
        it alone synthesizes, and it applies the tone only on a speech model
        that accepts one. Zero is the default delivery. */
    std::uint8_t tone;

    /** The character preset the speaker sent, with one added so zero means an
        ordinary utterance; the host derives the text and voice from it. */
    std::uint8_t preset;

    /** Whether the preset carried its own recorded voice, which plays instead
        of synthesized speech and gets no AI-generated annotation. The host
        recomputes it from its own copy of the speaker's character. */
    std::uint8_t preset_voiced;

    std::uint8_t padding[1];
};

static_assert(sizeof(message_chat) == 524);

struct message_voice {
    std::uint32_t speaker;
    std::int32_t scene;
    std::uint32_t sample_rate;
    std::uint32_t frame_count;
    std::uint32_t utterance;
    std::uint32_t flags;
};

static_assert(sizeof(message_voice) == 24);

/** The chunk closes its utterance; no chunks follow it. */
inline constexpr std::uint32_t voice_flag_last = 1u;

struct message_voice_status {
    std::uint32_t speaker;
    std::int32_t scene;
    std::uint32_t phase;
    std::uint32_t padding;
};

static_assert(sizeof(message_voice_status) == 16);

/** Sent only to the speaker whose message the room refused. */
struct message_chat_rejected {
    std::uint32_t reason;
    std::uint32_t padding;
};

static_assert(sizeof(message_chat_rejected) == 8);

struct message_cooldown {
    std::int32_t scene;
    std::uint32_t remaining_ms;
};

static_assert(sizeof(message_cooldown) == 8);

struct message_move {
    std::int32_t scene;
};

static_assert(sizeof(message_move) == 4);

/** An observer asks to be moved to the scene of one room presence. */
struct message_teleport {
    std::uint32_t target;
};

static_assert(sizeof(message_teleport) == 4);

struct message_stand {
    std::uint32_t target;
};

static_assert(sizeof(message_stand) == 4);

struct message_expression {
    std::uint32_t index;
};

static_assert(sizeof(message_expression) == 4);

struct message_admin_login {
    char password[password_capacity];
};

static_assert(sizeof(message_admin_login) == 64);

struct message_admin_result {
    std::uint8_t ok;
    std::uint8_t padding[3];
};

static_assert(sizeof(message_admin_result) == 4);

struct message_kick {
    std::uint32_t target;
};

static_assert(sizeof(message_kick) == 4);

/** A kick reports no reason to the client yet; `reason` stays on the wire as
    reserved so the message layout needs no protocol bump. */
struct message_kicked {
    std::uint8_t reason;
    std::uint8_t padding[3];
};

static_assert(sizeof(message_kicked) == 4);

/** What one computer player is doing. A bot the room still waits for
    character resources holds `WaitingSync`; `Joined` marks a bot playing in
    the map, and `Thinking` marks an online model call in flight; `Removed`
    tells the admin window to drop its row. */
enum class bot_status { WaitingSync = 0, Joined, Thinking, Removed };

/** What one line of a computer player's conversation is. The lines mirror the
    entries the room's brain sends to the online model, so an admin reads the
    same conversation the character experiences. */
enum class bot_entry_kind {
    Situational = 0,
    Heard,
    Reply,
    ToolCall,
    ToolResult,
    Notice,
    Observed,
};

/** Why the room refused to add a computer player; the admin window maps each
    value to its own localized text. */
enum class bot_add_reason {
    None = 0,
    NotEnabled,
    NoConfig,
    Capacity,
    CharacterUnavailable,
    NotAdmin,
};

inline constexpr std::size_t bot_entry_capacity = 1024;

/** One computer player's live statistics; the admin window keeps one row per
    bot and updates it from these. `context_tokens` is the context occupancy
    the last model call reported and `cache_permille` the share of the prompt
    the provider served from its cache, in thousandths. */
struct message_bot_state {
    std::uint32_t player_id;
    std::uint32_t context_tokens;
    std::uint16_t cache_permille;
    std::uint8_t status;
    std::uint8_t padding[1];
    char character_name[name_capacity];
};

static_assert(sizeof(message_bot_state) == 76);

/** One conversation line of a computer player, sent to admins as it happens
    or in answer to a history request. `ordinal` orders the lines of one bot's
    whole conversation, so older pages arrive below the newest ones. */
struct message_bot_entry {
    std::uint32_t player_id;
    std::uint32_t ordinal;
    std::uint8_t kind;
    std::uint8_t padding[3];
    char speaker[name_capacity];
    char text[bot_entry_capacity];
};

static_assert(sizeof(message_bot_entry) == 1100);

/** Asks the room for the current computer players, or, with a nonzero id, for
    `count` conversation lines older than `before_ordinal` of that one bot. */
struct message_bot_request {
    std::uint32_t player_id;
    std::uint32_t before_ordinal;
    std::uint16_t count;
    std::uint16_t padding;
};

static_assert(sizeof(message_bot_request) == 12);

/** The whole computer player list at once; an admin window rebuilds its rows
    from one snapshot instead of diffing singles. */
struct message_bot_list {
    std::uint32_t count;
    std::uint32_t padding;
    message_bot_state bots[max_players];
};

static_assert(sizeof(message_bot_list) == 2440);

/** Whether adding one computer player succeeded, and why not when it did not;
    sent only to the admin that asked for the addition. */
struct message_bot_result {
    std::uint8_t ok;
    std::uint8_t reason;
    std::uint8_t padding[2];
};

static_assert(sizeof(message_bot_result) == 4);

/** One host-wide announcement; it plays in every scene without a speaker
    name, ignores the speech cooldown and then triggers the cooldown again. */
struct message_broadcast {
    char text[chat_capacity];
};

static_assert(sizeof(message_broadcast) == chat_capacity);

/** One actor the host staged for the running script line: the sprite file it
    resolved from the host's own libraries, the position (0 center, 1 left, 2
    right) and whether the sprite is a humanoid bust. The client maps `sprite`
    to the file its content cache already holds, so staging a line never needs
    the script or its bound map on the client. */
struct message_script_actor {
    char sprite[rel_capacity];
    std::uint32_t position;
    std::uint8_t humanoid;
    std::uint8_t padding[3];
};

static_assert(sizeof(message_script_actor) == 520);

/** Starts or ends a script playback on every client, and repeats the running
    state to a late joiner so it hides its controls and joins the story at
    once. `name` is the playing script's display name. */
struct message_script_state {
    std::uint8_t active;
    std::uint8_t padding[3];
    std::uint32_t total_lines;
    char name[name_capacity];
};

static_assert(sizeof(message_script_state) == 72);

/** One staged line: everything a client draws without reading the script or its
    bound map, because the host resolved the background and sprite files and the
    voice. `utterance` is the room voice queued for the line, zero when it has
    none. `scene` and `music` are reserved and stay zero: the line's audio is
    placed by the voice chunks, which every listener re-scenes to its own
    position, and its music switches ride the GlobalMusic broadcast. */
struct message_script_line {
    std::uint32_t line;
    std::uint32_t total_lines;
    std::uint32_t utterance;
    std::uint32_t music;
    std::uint32_t actor_count;
    std::int32_t scene;
    std::uint8_t voiced;
    std::uint8_t preset_voiced;
    std::uint8_t padding[2];
    char background[rel_capacity];
    char text[chat_capacity];
    char name[name_capacity];
    std::uint8_t color[3];
    std::uint8_t padding2[1];
    message_script_actor actors[max_script_actors];
};

static_assert(sizeof(message_script_line) == 2680);

struct message_ping {
    std::uint32_t token;
};

static_assert(sizeof(message_ping) == 4);

/** A join screen's lightweight probe of whether a room is up; it never makes
    the sender a member and the room answers without a handshake. */
struct message_query {
    std::uint32_t token = 0;
    std::uint32_t padding = 0;
};

static_assert(sizeof(message_query) == 8);

/** The answer to a query, carrying only what the join list draws; the token is
    echoed so a probe can drop a reply that answers an older request. */
struct message_query_reply {
    std::uint32_t token = 0;
    std::uint16_t protocol = 0;
    std::uint16_t padding = 0;
    std::uint32_t capacity = 0;
    std::uint32_t players = 0;
    char room_name[name_capacity] = {};
    char game_version[game_version_capacity] = {};
};

static_assert(sizeof(message_query_reply) == 112);

/** One playable role of the room. `preview` is the hash of the character's
    first sprite, so a card can show it before the character is claimed. */
struct message_role_entry {
    char character_id[id_capacity];
    char character_name[name_capacity];
    std::uint8_t color[3];
    std::uint8_t unique;
    std::uint8_t taken;
    std::uint8_t has_preview;
    std::uint8_t padding[1];
    std::uint8_t preview[hash_size];
};

static_assert(sizeof(message_role_entry) == 167);

struct message_roles {
    std::uint32_t count;
    std::uint32_t padding;
    message_role_entry roles[max_roles];
};

static_assert(sizeof(message_roles) == 5352);

/** A claim the room refused, so the player has to choose another role. */
struct message_role_denied {
    char character_id[id_capacity];
};

static_assert(sizeof(message_role_denied) == 64);

/** How many retained lines a unique role hands to its next player. */
inline constexpr std::size_t history_restore_limit = 32;

/** One restored history line; the server sends a run of them behind a
    `message_history` count. `bot` marks a line a computer player spoke, so the
    history panel can annotate it without the stored text ever changing. */
struct message_history_line {
    char name[name_capacity];
    char text[chat_capacity];
    std::uint8_t color[3];
    std::uint8_t bot;

    /** Whether the room synthesized a voice for this utterance; a restored line
        carries no utterance id, so the history panel can only show a disabled
        button for it. */
    std::uint8_t voiced;

    /** Whether the voice came from a character preset, which carries no
        AI-generated annotation. */
    std::uint8_t preset_voiced;

    std::uint8_t padding[2];
};

static_assert(sizeof(message_history_line) == 584);

struct message_history {
    std::uint32_t count;
    std::uint32_t padding;
};

static_assert(sizeof(message_history) == 8);

/** Why the room went away, sent before the host drops every connection so a
    client can name the reason instead of only reporting a lost connection.
    `reason` holds a localization key, the way `message_reject` does. */
struct message_room_closed {
    char reason[reason_capacity];
};

static_assert(sizeof(message_room_closed) == 128);

/** The smallest payload a receiver must hold before it may read the fields of
    `type`; zero where the message carries nothing the receiver reads, so a
    handler cannot start from a packet shorter than the message it parses. */
constexpr std::size_t message_min_size(msg type) {
    switch (type) {
    case msg::Hello:
        return sizeof(message_hello);
    case msg::Welcome:
        return sizeof(message_welcome);
    case msg::Reject:
        return sizeof(message_reject);
    case msg::RoomState:
        return sizeof(message_room_state);
    case msg::CatalogEntry:
        return sizeof(message_catalog_entry);
    case msg::CatalogEnd:
        return sizeof(message_catalog_end);
    case msg::CatalogRemove:
        return sizeof(message_catalog_remove);
    case msg::UploadOffer:
        return sizeof(message_upload_offer);
    case msg::UploadEnd:
        return sizeof(message_upload_end);
    case msg::UploadRequest:
        return sizeof(message_upload_request);
    case msg::ResourceNeed:
        return sizeof(message_resource_need);
    case msg::ResourcePart:
        return sizeof(message_resource_part);
    case msg::ResourceReady:
        return sizeof(message_resource_ready);
    case msg::CatalogState:
        return sizeof(message_catalog_state);
    case msg::Enter:
        return sizeof(message_claim);
    case msg::EnterAccepted:
        return sizeof(message_enter_accepted);
    case msg::Chat:
        return sizeof(message_chat);
    case msg::Voice:
        return sizeof(message_voice);
    case msg::Cooldown:
        return sizeof(message_cooldown);
    case msg::Move:
        return sizeof(message_move);
    case msg::Teleport:
        return sizeof(message_teleport);
    case msg::Stand:
        return sizeof(message_stand);
    case msg::Expression:
        return sizeof(message_expression);
    case msg::AdminLogin:
        return sizeof(message_admin_login);
    case msg::AdminResult:
        return sizeof(message_admin_result);
    case msg::Kick:
        return sizeof(message_kick);
    case msg::Ping:
        return sizeof(message_ping);
    case msg::Pong:
        return sizeof(message_ping);
    case msg::Roles:
        return sizeof(message_roles);
    case msg::RoleDenied:
        return sizeof(message_role_denied);
    case msg::RoleHistory:
        return sizeof(message_history);
    case msg::VoiceStatus:
        return sizeof(message_voice_status);
    case msg::ChatRejected:
        return sizeof(message_chat_rejected);
    case msg::WaitStatus:
        return sizeof(message_wait_status);
    case msg::GlobalMusic:
        return sizeof(message_global_music);
    case msg::RoomClosed:
        return sizeof(message_room_closed);
    case msg::BotAdd:
        return sizeof(message_claim);
    case msg::BotListRequest:
        return sizeof(message_bot_request);
    case msg::BotHistoryRequest:
        return sizeof(message_bot_request);
    case msg::BotList:
        return sizeof(message_bot_list);
    case msg::BotState:
        return sizeof(message_bot_state);
    case msg::BotEntry:
        return sizeof(message_bot_entry);
    case msg::BotResult:
        return sizeof(message_bot_result);
    case msg::Broadcast:
        return sizeof(message_broadcast);
    case msg::ScriptState:
        return sizeof(message_script_state);
    case msg::ScriptLine:
        return sizeof(message_script_line);
    case msg::Query:
        return sizeof(message_query);
    case msg::QueryReply:
        return sizeof(message_query_reply);
    default:
        return 0;
    }
}

/** The text held by a fixed wire buffer, bounded by its own capacity so an
    unterminated buffer received from the network cannot be read past its end.
 */
inline std::string_view wire_text(const char *field, std::size_t capacity) {
    if (field == nullptr || capacity == 0) {
        return {};
    }

    const char *end =
        static_cast<const char *>(std::memchr(field, 0, capacity));

    return std::string_view(field, end != nullptr
                                       ? static_cast<std::size_t>(end - field)
                                       : capacity);
}

/** Compares the whole game version of a hello with the local build; a field
    clipped on the wire can never pass as the longer version it came from. */
inline bool game_version_matches(const message_hello &hello,
                                 std::string_view expected) {
    return wire_text(hello.game_version, game_version_capacity) == expected;
}

/** Stores `text` in a fixed wire buffer, always leaving a terminating NUL. */
inline void wire_copy(char *field, std::size_t capacity,
                      std::string_view text) {
    if (field == nullptr || capacity == 0) {
        return;
    }

    const std::size_t length =
        text.size() < capacity - 1 ? text.size() : capacity - 1;

    if (length > 0) {
        std::memcpy(field, text.data(), length);
    }

    field[length] = '\0';
}

} // namespace manotete::game::net
