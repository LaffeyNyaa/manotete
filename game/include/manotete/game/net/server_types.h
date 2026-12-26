#ifndef MANOTETE_GAME_NET_SERVER_TYPES_H
#define MANOTETE_GAME_NET_SERVER_TYPES_H

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "manotete/engine/core/bytes.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/item/item.h"
#include "manotete/game/net/accept_wait.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/protocol_wire.h"
#include "manotete/game/net/server_limits.h"

namespace manotete::game::data {
struct character;
} // namespace manotete::game::data

namespace manotete::game::net {
struct server_catalog_entry {
    std::array<std::uint8_t, hash_size> hash{};
    std::uint32_t size = 0;
    std::uint32_t owner = 0;
    std::uint32_t provider = 0;
    std::uint8_t kind = 0;
    std::string rel;
};

struct server_resource {
    std::array<std::uint8_t, hash_size> hash{};
    std::uint32_t size = 0;
    std::string rel;
    std::string path;
    bool available = false;

    /// Polling schedule for the file on disk that has not been found yet: a
    /// miss doubles the wait up to the ceiling, and a bot's admission check
    /// resets it to the base interval so an entry the room is waiting on is
    /// never delayed by a backoff earned while nobody needed it.
    std::uint64_t check_ticks = 0;

    std::uint32_t check_delay_ms = server_resource_check_interval_ms;

    /// The peer whose upload currently fills `incoming`, or zero while nothing
    /// arrives; providers upload in parallel, so every resource names its own
    /// sender instead of the room keeping one global transfer.
    std::uint32_t uploading_peer = 0;

    /// Whether the room already told its peers these bytes are ready, so the
    /// notice goes out once instead of on every frame that keeps them.
    bool announced = false;

    std::vector<std::uint8_t> incoming;
    std::uint32_t incoming_chunks = 0;
    std::uint32_t incoming_chunk_count = 0;

    /// Bytes this resource reserves from the room's upload budget; the room
    /// reserves the whole file when it asks a provider for it, so the buffer
    /// it later fills cannot fail to fit, and both are released together.
    std::size_t incoming_accounted = 0;
};

/// One file the room streams to a peer. Several run at once, interleaved a
/// chunk at a time, so a large file never blocks the rest of a catalog; every
/// chunk is read from the catalogued cached file when it is sent, so a queued
/// transfer holds a path instead of the file's bytes.
struct server_transfer {
    std::array<std::uint8_t, hash_size> hash{};
    std::string path;
    std::uint32_t size = 0;
    std::uint32_t index = 0;
    std::uint32_t chunk_count = 0;
};

/// One file the room recently queued for a peer, so a repeated need from that
/// peer is ignored until the first transfer's chunks can reach it.
struct server_sent_transfer {
    std::array<std::uint8_t, hash_size> hash{};
    std::uint64_t ticks = 0;
};

/// The length probe in flight: a worker only ever writes the atomic, and the
/// token tells the room whether the answer still belongs to the request it
/// waits for. A probe abandoned by a stop or a newer request writes into a slot
/// nobody reads any more.
struct music_length_probe {
    std::uint64_t token = 0;
    std::string path;
    std::shared_ptr<std::atomic<std::uint64_t>> length_ms;
};

/// Authoritative item state kept by the host outside the room lifecycle: the
/// committed items, the two-phase pending edit every online client confirms,
/// and the last scene each persistent player identity visited.
struct server_item_state {
    std::vector<item::definition> items;
    std::uint32_t generation = 0;
    std::uint32_t next_id = 1;
    bool pending_active = false;
    std::uint32_t pending_generation = 0;
    std::uint64_t pending_ticks = 0;
    std::vector<item::definition> pending_items;
    std::vector<std::uint32_t> pending_confirmed;
    std::uint32_t pending_admin = 0;
    item_admin_action pending_action = item_admin_action::Create;
    std::uint32_t pending_item_id = 0;
    std::unordered_map<std::string, std::int32_t> last_scenes;
    std::mt19937_64 rng{std::random_device{}()};
    bool loaded = false;

    /// The committed list encoded once and kept until the generation moves, so
    /// a small request cannot make the room re-encode hundreds of kilobytes of
    /// records per message; a row edit that keeps the generation still
    /// refreshes this through `item_broadcast_committed`.
    std::vector<std::uint8_t> committed_packet;

    std::uint32_t committed_packet_generation = 0;

    bool committed_packet_valid = false;
};

struct server_peer {
    std::uint32_t id = 0;
    bool hello = false;

    /// When the connection was accepted. A peer still silent long after this
    /// point is dropped, so a socket that never completes its handshake cannot
    /// hold a slot forever.
    std::uint64_t connected_ticks = 0;

    /// The persistent client identity supplied by the hello handshake; empty
    /// for legacy peers and filled with a peer-derived fallback by the server.
    std::array<char, id_capacity> player_uuid{};

    /// This peer entered the room through the join screen, so it counts as a
    /// player in every room snapshot and against the capacity.
    bool joined = false;

    bool entered = false;
    bool ready = false;
    bool ingame = false;
    bool admin = false;
    bool observer = false;
    bool manifest_done = false;
    bool uploads_complete = false;
    std::uint32_t missing = 0;

    /// The room's catalog sequence when this peer last reported its missing
    /// count; an entry published at sequence S is only known to it after a
    /// report above S.
    std::uint32_t catalog_state_seq = 0;

    std::uint64_t ping_sent = 0;
    std::uint32_t ping_token = 0;
    std::uint64_t disconnect_at = 0;

    /// The last room-wide state change this peer published, so a flood of
    /// expression, standing or scene commands is throttled instead of
    /// broadcasting a snapshot per command to every peer.
    std::uint64_t state_change_ticks = 0;

    /// The tick this peer may search for an item again from; a search that
    /// arrives earlier is dropped silently, so the cooldown is per player
    /// instead of shared by the room.
    std::uint64_t item_search_ready_ms = 0;

    /// Failed admin logins since the last success, and the tick before which
    /// another attempt is ignored; a guessing loop is made to wait instead of
    /// answering every guess.
    std::uint32_t admin_attempts = 0;

    std::uint64_t admin_next_try_ticks = 0;

    /// The last time this peer's offer budget was refilled, the offers it has
    /// left until then, so a manifest burst passes while an endless stream is
    /// slowed to the throttle's cadence.
    std::uint64_t offer_ticks = 0;

    std::size_t offer_credit = 0;

    /// The wait status last sent to this client, so an unchanged one is not
    /// repeated on every server update.
    bool wait_sent = false;

    accept_wait wait_reason = accept_wait::None;
    std::uint32_t wait_player = 0;
    std::uint32_t wait_missing = 0;

    /// Whether the room skipped the last snapshot broadcast for this peer
    /// because its queue had stopped draining; the drain pass sends the
    /// current snapshot once the queue clears, so a weak link catches up on
    /// the newest state instead of keeping the picture from before its stall.
    /// Whether the room skipped this peer's last whole-room snapshot because
    /// its queue had stopped draining; the drain pass resends the current
    /// snapshot once the queue clears, so a stalled link catches up on one
    /// fresh copy instead of a queue of stale ones.
    bool room_snapshot_due = false;

    message_player info{};

    /// The files this peer is receiving right now; several run at once so a
    /// large file never holds back the rest of its catalog.
    std::vector<server_transfer> transfers;

    /// Files the room queued for this peer lately, so a ResourceNeed it repeats
    /// before seeing the first chunks does not queue the same file twice.
    std::array<server_sent_transfer, server_recent_transfer_limit>
        recent_transfers{};

    std::uint8_t recent_transfer_cursor = 0;

    /// Whether the room currently asks this peer for one resource's bytes.
    /// Several providers upload at once, but each sends one file at a time so
    /// its disk never has to serve several reads at once.
    bool uploading = false;

    std::array<std::uint8_t, hash_size> uploading_hash{};

    /// When the room last asked this peer for the file it is uploading.
    std::uint64_t upload_ticks = 0;

    /// When the last chunk of that file arrived; the watchdog drops a transfer
    /// that made no progress for `server_upload_timeout_ms`, so a dead provider
    /// cannot keep the file unavailable for everyone else.
    std::uint64_t upload_progress_ticks = 0;

    std::array<std::uint8_t, hash_size> pending_hash{};

    /// Records `now` and reports whether this peer may publish a room-wide
    /// state change; repeats inside the throttle interval are dropped.
    /// @param now Current tick count in milliseconds.
    /// @return True when a state change may be published now.
    bool state_change_due(std::uint64_t now);

    /// The same throttle for upload offers, so a client that keeps offering
    /// files cannot broadcast one catalog row to the whole room per message.
    /// @param now Current tick count in milliseconds.
    /// @return True when an offer may be accepted now.
    bool offer_due(std::uint64_t now);
};

/// A resource file whose bytes are being read and re-verified on a worker
/// thread; only bytes that still hash to the requested digest are sent. The
/// worker leaves the verified size only, and the sender streams the file from
/// `path` afterwards, so no whole-file buffer crosses the thread boundary.
struct resource_read {
    std::uint32_t peer = 0;
    std::array<std::uint8_t, hash_size> hash{};
    std::array<std::uint8_t, hash_size> actual{};
    std::string rel;
    std::string path;
    std::uint32_t size = 0;
    bool matched = false;
};

/// One line of a unique role's conversation, retained on the host. `bot`
/// travels with the line so a new player can annotate a computer player's
/// utterance in the history panel without the retained text changing.
struct server_history_line {
    std::string name;
    std::string text;
    std::array<std::uint8_t, 3> color{};
    bool bot = false;

    /// Whether the room queued a voice for this utterance; a restored line
    /// carries only the flag, never an utterance id.
    bool voiced = false;

    /// Whether that voice came from a character preset, which carries no
    /// AI-generated annotation.
    bool preset_voiced = false;
};

/// One file a host-library bot's character references, read and hashed on a
/// worker so adding the bot never hashes on the frame loop. `ok` is false when
/// the file was missing, too large or unreadable, which matches a synchronous
/// publish failure.
struct bot_publish_file {
    resource_kind kind = resource_kind::MapJson;
    std::string rel;
    std::string path;
    std::uint32_t size = 0;
    std::array<std::uint8_t, hash_size> digest{};
    bool ok = false;
};

/// A whole character's files hashed as one worker job, so the queue preserves
/// the order a synchronous publish produced and the character.json gates the
/// rest.
struct bot_publish_batch {
    std::vector<bot_publish_file> files;
};

/// One host file published from the machine's own data directory, hashed on a
/// worker so the frame loop never reads the file itself; `ok` is false when
/// the file vanished, outgrew the offer limit or could not be read.
struct local_publish_result {
    resource_kind kind = resource_kind::MapJson;
    std::string rel;
    std::string path;
    std::uint32_t size = 0;
    std::array<std::uint8_t, hash_size> digest{};
    bool owned = false;
    bool ok = false;
};

/// A playable role the room provides. A unique role keeps a room-owned
/// presence in the map so its position and history outlive its player.
struct server_role {
    std::string character_id;
    std::string name;
    std::array<std::uint8_t, 3> color{};
    std::array<std::uint8_t, hash_size> preview{};
    bool has_preview = false;
    bool unique = false;

    /// The peer playing this role; zero while nobody is, and always zero for a
    /// shared role.
    std::uint32_t holder = 0;

    /// The id this role's room-owned presence is listed under.
    std::uint32_t virtual_id = 0;

    message_player info{};
    std::vector<server_history_line> history;
};

/// One preset voice the room streams: the file is decoded on a worker, then the
/// main thread broadcasts its PCM chunks at the clip's own pace, so a recorded
/// preset voice follows the ordinary voice path and its history replay.
struct preset_voice {
    std::uint32_t speaker = 0;
    std::optional<std::int32_t> scene;
    std::uint32_t utterance = 0;
    std::uint32_t sample_rate = 0;
    std::vector<std::int16_t> samples;
    std::size_t next_frame = 0;
    std::uint64_t next_ticks = 0;

    /// Set when the file could not be decoded; the room publishes no audio for
    /// the utterance, which already carries its text.
    bool failed = false;

    /// Set under `preset_mutex` when a newer utterance replaced this voice
    /// while it decoded, so the worker that already passed its liveness check
    /// drops the late result instead of streaming it over the replacement.
    bool cancelled = false;
};

/// One broadcast voice stream as the bot scheduling sees it: the utterance id,
/// its projected playback end (clients queue per speaker, so each chunk pushes
/// the end forward by its own duration from the later of the old end and now)
/// and the flags that let a stream resolve even when its closing chunk never
/// arrives.
struct server_voice_stream {
    std::uint32_t utterance = 0;
    std::uint32_t speaker = 0;
    std::optional<std::int32_t> scene;
    std::uint64_t started_ticks = 0;
    std::uint64_t last_chunk_ticks = 0;
    std::uint64_t projected_end_ticks = 0;
    std::uint64_t finished_ticks = 0;
    bool chunk_seen = false;
    bool terminal_seen = false;
};

/// The wait status of one client, measured against its own progress and
/// the rest of the room.
struct accept_view {
    accept_wait reason = accept_wait::None;
    std::uint32_t player = 0;
    std::uint32_t missing = 0;
};

/// What one peer's attempt to become a room member ended as; a full room
/// refuses a newcomer, while a peer that is already a member is not refused
/// when a computer player took the last slot in the meantime.
enum class join_admission : std::uint8_t { Joined = 0, AlreadyMember, Full };

/// The whole cast indexed by id, resolved once per playback.
using character_cast =
    std::unordered_map<std::string_view, const data::character *>;
} // namespace manotete::game::net

namespace manotete::game::net::server_detail {
/// Which stage of the shared utterance pipeline stopped an utterance; only
/// `Published` reached the room.
enum class chat_pipeline : std::uint8_t { Published = 0, Cooldown, Blocked };

/// Which utterance's stream one call speaks about: the utterance id, the
/// speaker and the scene it came from. A struct so an id can never be passed
/// in another's place.
struct voice_stream_id {
    std::uint32_t utterance = 0;
    std::uint32_t speaker = 0;
    std::optional<std::int32_t> scene;
};

/// The audio shape of one arriving chunk: its rate, its frame count and
/// whether it closes the stream. A struct so rate and count stay in order.
struct voice_chunk_shape {
    std::uint32_t sample_rate = 0;
    std::uint32_t frame_count = 0;
    bool last = false;
};
} // namespace manotete::game::net::server_detail

#endif // MANOTETE_GAME_NET_SERVER_TYPES_H
