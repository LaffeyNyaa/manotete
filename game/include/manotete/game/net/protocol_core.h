#ifndef MANOTETE_GAME_NET_PROTOCOL_CORE_H
#define MANOTETE_GAME_NET_PROTOCOL_CORE_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <span>
#include <string_view>

#include "manotete/engine/core/bytes.h"

namespace manotete::game::net {
inline constexpr std::uint32_t protocol_version = 20U;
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
inline constexpr std::uint32_t max_transfer_chunks = 4096U;

/// How many resources one peer may have in flight at once, so a small
/// metadata file never waits behind a large scene and a slow read of one file
/// cannot idle the whole sync.
inline constexpr std::uint32_t max_parallel_transfers = 4U;

inline constexpr std::uint64_t max_offer_bytes =
    static_cast<std::uint64_t>(chunk_size) * max_transfer_chunks;

/// How many wire chunks a file of `total_size` bytes occupies.
std::uint32_t chunk_count_of(std::uint64_t total_size);

/// One framed resource chunk: where its payload starts inside the file and how
/// many bytes that payload carries.
struct resource_part_span {
    std::uint32_t offset = 0;
    std::uint32_t bytes = 0;
};

/// Which chunk of a file a frame carries: its ordinal, the file's chunk count
/// and its total size. A struct so an ordinal can never land in the size's
/// slot on the wire.
struct resource_chunk_header {
    std::uint32_t chunk_index = 0;
    std::uint32_t chunk_count = 0;
    std::uint32_t total_size = 0;
};

/// Frames one chunk of a `total_size` byte file inside `buffer` and reports
/// where its payload lies. The serving room streams a cached file and a client
/// streams its upload through this same framing, so both directions put
/// identical bytes on the wire; the caller writes the payload right after the
/// header.
resource_part_span frame_resource_part(std::uint8_t *buffer,
                                       engine::core::const_byte_span hash,
                                       const resource_chunk_header &part);

inline constexpr std::size_t max_scenes = 128;

/// Ordinal in the room's global playlist; the maximum value means no track.
inline constexpr std::uint32_t no_music_index =
    std::numeric_limits<std::uint32_t>::max();

enum class msg : std::uint8_t {
    /// The wire never carries zero; it stays as the known-invalid value so an
    /// inbound integer outside the protocol can be converted into a real
    /// enumerator instead of aliasing a live message.
    Unknown = 0,
    Hello,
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
    Query,
    QueryReply,
    ScriptAdd,
    ScriptRemove,
    ScriptPlay,
    ScriptStop,
    ScriptList,
    ScriptResult,
    ItemListRequest,
    ItemCreate,
    ItemUpdate,
    ItemDelete,
    ItemAction,
    ItemSyncConfirm,
    ItemList,
    ItemPending,
    ItemResult,
    ItemEvent,
};

/// One past the highest message value, so a table indexed by `msg` can be sized
/// and compile-time checked against the enum instead of a magic count.
inline constexpr std::size_t msg_count =
    static_cast<std::size_t>(msg::ItemEvent) + 1;

/// Converts one inbound wire integer into a real `msg` value. The enum's narrow
/// base would silently alias an out-of-range integer onto a live message, so
/// every receive path must convert through here; a value the protocol does not
/// name becomes `msg::Unknown` and takes the receiver's unknown-message path,
/// exactly as the wide enum did before.
msg msg_from_wire(std::uint32_t type);

enum class resource_kind : std::uint8_t {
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
    ScriptSnapshot,
    ItemImage,
};

/// Speaking characters one script line can stand on stage.
inline constexpr std::size_t max_script_actors = 3;

/// The stage a room reports for one utterance after the text is broadcast.
enum class voice_status_phase : std::uint8_t {
    Clear = 0,
    Translating,
    Synthesizing,
};

/// Why the host holds a client on the loading screen before letting it in.
/// `None` means the client may enter as soon as the room allows it.
/// `VoicePrint` is never produced anymore; its value stays so the wire enum
/// keeps its numbering.
enum class accept_wait : std::uint8_t {
    None = 0,
    Ready,
    Resources,
    Uploads,
    VoiceRole,
    VoicePrint,
};

/// The smallest payload a receiver must hold before it may read the fields of
/// `type`; zero where the message carries nothing the receiver reads, so a
/// handler cannot start from a packet shorter than the message it parses.
std::size_t message_min_size(msg type);

/// The text held by a fixed wire buffer, bounded by its own capacity so an
/// unterminated buffer received from the network cannot be read past its end.
std::string_view wire_text(std::span<const char> field);

/// The same read through an explicit pointer and length, for buffers that are
/// not a contiguous container the span can deduce from.
std::string_view wire_text(const char *field, std::size_t capacity);

/// Stores `text` in a fixed wire buffer, always leaving a terminating NUL.
void wire_copy(std::span<char> field, std::string_view text);

/// The same write through an explicit pointer and length.
void wire_copy(char *field, std::size_t capacity, std::string_view text);

/// Copies a borrowed digest into an owned hash field, so every resource
/// pipeline hop bridges the byte views and the uint8 wire storage through one
/// place instead of open-coding the conversion.
void hash_store(engine::core::const_byte_span hash,
                std::array<std::uint8_t, hash_size> &out);
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_PROTOCOL_CORE_H
