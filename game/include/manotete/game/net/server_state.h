#ifndef MANOTETE_GAME_NET_SERVER_STATE_H
#define MANOTETE_GAME_NET_SERVER_STATE_H

#include <array>
#include <atomic>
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
#include "manotete/engine/platform/file.h"
#include "manotete/game/net/boot_digests.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/protocol_wire.h"
#include "manotete/game/net/script_host.h"
#include "manotete/game/net/server_bots.h"
#include "manotete/game/net/server_limits.h"
#include "manotete/game/net/session.h"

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

struct server_peer {
    std::uint32_t id = 0;
    bool hello = false;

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

    /// The wait status last sent to this client, so an unchanged one is not
    /// repeated on every server update.
    bool wait_sent = false;

    accept_wait wait_reason = accept_wait::None;
    std::uint32_t wait_player = 0;
    std::uint32_t wait_missing = 0;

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

struct server_state {
    server_state(session &session, const boot_digests &digests);

    /// Drops the extracted snapshot libraries and the folder they were
    /// extracted to; the shared library files themselves stay untouched.
    ~server_state();

    server_state(const server_state &) = delete;
    server_state &operator=(const server_state &) = delete;
    server_state(server_state &&) = delete;
    server_state &operator=(server_state &&) = delete;

    void send(std::uint32_t peer, msg type, const void *data,
              std::size_t size) const;

    void send_bulk(std::uint32_t peer, msg type, const void *data,
                   std::size_t size) const;

    void broadcast(msg type, const void *data, std::size_t size,
                   bool ingame_only);

    server_catalog_entry *catalog_add(const message_upload_offer &offer);

    [[nodiscard]] server_resource *
    resource_find(engine::core::const_byte_span hash);

    /// The same lookup for readers that only inspect the room, such as the
    /// bot membership's catalog checks.
    [[nodiscard]] const server_resource *
    resource_find(engine::core::const_byte_span hash) const;

    server_resource *resource_ensure(engine::core::const_byte_span hash,
                                     std::uint32_t size, std::string_view rel);

    void service_uploads();
    void send_catalog(std::uint32_t peer_id);

    /// Tells every peer the room now holds these bytes, once per resource.
    void announce_available(server_resource &resource);

    void handle_upload_part(server_peer &peer,
                            const message_resource_part &part,
                            std::size_t size);

    void handle_upload_done(server_peer &peer);

    void handle_resource_need(server_peer &peer,
                              const message_resource_need &need);

    void collect_reads();
    void update_downloads();

    /// Drops one resource's partial upload and the budget it charged, so every
    /// abandonment path releases the buffer's capacity as well.
    void drop_incoming(server_resource &resource);

    /// Records a transfer the room just queued for a peer, so the peer's
    /// repeat need inside the grace window is recognized.
    static void remember_transfer(server_peer &peer,
                                  engine::core::const_byte_span hash,
                                  std::uint64_t now);

    /// Whether the room already queued this file for the peer inside the grace
    /// window.
    static bool transfer_recent(const server_peer &peer,
                                engine::core::const_byte_span hash,
                                std::uint64_t now);

    /// Drops resources nothing references any more; a room that synced files
    /// whose providers left must not hold every entry forever. Called only at
    /// points where no caller keeps a resource pointer.
    void reclaim_resources();

    /// Logs resident, peak, peer, resource, upload and queued bytes, so a
    /// long-serving host shows when it grows; the platform reports nothing on
    /// Windows, where this returns silently.
    void log_memory();

    session *owner = nullptr;
    std::vector<server_catalog_entry> catalog;
    std::vector<server_resource> resources;
    std::vector<server_peer> peers;
    std::vector<server_bot> bots;
    std::uint32_t next_bot_id = bot_player_id_base;

    /// The next id a preset utterance takes; preset voices own the top half of
    /// the utterance range so the synthesizer never reuses one.
    std::uint32_t next_preset_utterance = preset_utterance_base;

    /// The broadcast voices the bots are still waiting on, so a bot speaks only
    /// after the previous utterance's audio really drained instead of after a
    /// text estimate of its length.
    std::vector<server_voice_stream> voice_streams;

    /// The send buffer every broadcast voice chunk is built in: the network
    /// layer copies a packet before `send` returns, so one vector serves every
    /// chunk of a frame and only grows when a chunk needs more than it holds.
    std::vector<std::uint8_t> voice_buffer;

    /// The scratch buffer every streamed download chunk is framed in, kept for
    /// the room like the voice buffer instead of a fresh sixteen-kilobyte stack
    /// array per pass.
    std::vector<std::uint8_t> download_buffer;

    /// The buffer every room snapshot is encoded into: the broadcast runs at
    /// the merge cadence, so one growing vector serves the whole serving life
    /// instead of allocating a packet per frame.
    std::vector<std::uint8_t> room_packet;

    /// The scratch packet every catalog batch is encoded into, reused instead
    /// of building a fresh vector for each peer and each published row.
    std::vector<std::uint8_t> catalog_packet;

    /// The rows one catalog batch is assembled in before encoding, kept on the
    /// room so sending a catalog needs no per-call batch allocation.
    std::array<message_catalog_entry, catalog_batch_limit> catalog_batch{};

    /// The scratch packet a role's history restore is encoded into; the send
    /// copies the bytes before it returns, so one buffer serves every restore.
    std::vector<std::uint8_t> history_buffer;

    /// The standing presences rebuilt in place for the shared standing rules;
    /// joining and leaving run on every move and command, so the room reuses
    /// one vector instead of allocating a room list per call.
    std::vector<message_player> standing_buffer;

    /// The open read handles of the files the room is streaming, keyed by path:
    /// reopening a cached file per chunk let the open cost dominate an
    /// eight-megabyte resource, and two peers asking for the same file share
    /// one handle because every read seeks before it reads.
    std::unordered_map<std::string,
                       std::unique_ptr<engine::platform::file::stream>>
        stream_handles;

    /// Bytes the room reserves across every partial upload right now; a file
    /// is reserved before its provider is asked, so a second provider cannot
    /// claim the budget the first one's buffer needs.
    std::size_t upload_bytes = 0;

    /// The online chat model the room's brains call; empty when the room runs
    /// without computer players.
    std::string bots_provider;

    std::string bots_model;
    std::string bots_key;

    /// One worker pool for the bots' model calls; the brains submit and poll
    /// their own completion slots.
    std::unique_ptr<engine::core::task_pool> bot_tasks;

    std::array<std::uint64_t, max_scenes> cooldown_until{};
    std::vector<server_role> roles;

    /// The global playlist ordinal the room is currently playing, with the
    /// tick it started at; the host owns it because only the host's tracks
    /// reach their end.
    std::uint32_t music_index = no_music_index;

    /// Counts the CatalogState reports the room processed; a script publish
    /// ticket is the value at the moment its files were registered.
    std::uint32_t catalog_state_seq = 0;

    std::uint64_t music_started_ticks = 0;
    std::uint64_t music_length_ms = 0;
    std::uint64_t music_probe_token = 0;

    /// The length probe in flight and the ticks of the last playlist retry;
    /// both belong to the room, so a second room in the same process starts
    /// without inheriting the first one's pending answer.
    music_length_probe music_probe;

    std::uint64_t music_retry_ticks = 0;

    /// The last time the log reported an unavailable resource a peer asked for;
    /// a client repeats its request until the transfer starts, so one line per
    /// interval says the same thing without flooding the log.
    std::uint64_t need_warn_ticks = 0;

    /// The last time the log reported a cached file that could not be read; a
    /// client retries that transfer, so the warning follows the same interval
    /// instead of repeating every retry.
    std::uint64_t read_warn_ticks = 0;

    /// The last time the log reported why a peer is still held outside.
    std::uint64_t accept_log_ticks = 0;

    /// The last time the room pruned unreferenced resources.
    std::uint64_t reclaim_ticks = 0;

    /// The last time the room logged its memory figures.
    std::uint64_t memory_log_ticks = 0;

    std::uint64_t ping_ticks = 0;

    /// Room-snapshot broadcast scheduling: every update frame numbers itself,
    /// and a broadcast that finds the frame already flushed defers a merged
    /// snapshot to the next interval instead of shipping another full state.
    /// The first event of a frame still ships on the spot.
    std::uint64_t room_frame = 0;

    std::uint64_t room_flushed_frame = 0;
    std::uint64_t room_broadcast_ticks = 0;

    /// Catalog and resource rows remembered from the last lookup, the way the
    /// client mirrors the room's catalog: re-scanning a table the size of a
    /// whole library once per offered file made every catalog burst quadratic.
    /// Rows shift when a peer's rows are pruned, so a recording only counts
    /// while its row still matches the key, and those two bulk removals
    /// rebuild the tables outright.
    mutable std::unordered_map<std::string, std::size_t> catalog_rows;

    mutable std::unordered_map<std::string, std::size_t> resource_rows;

    std::array<std::uint8_t, hash_size> thumbnail_hash{};
    std::mutex reads_mutex;
    std::vector<std::shared_ptr<resource_read>> reads_done;
    std::vector<std::shared_ptr<resource_read>> reads_running;

    /// Bot-published host files hashed on a worker; the server thread registers
    /// them in batch order before the next admission pass.
    std::mutex bot_publish_mutex;

    std::deque<bot_publish_batch> bot_publish_done;

    /// Guards `preset_pending` and `preset_done`; the decode workers push, the
    /// main thread drains.
    std::mutex preset_mutex;

    /// Preset voices decoding on a worker; a speaker keeps at most one.
    std::vector<std::shared_ptr<preset_voice>> preset_pending;

    std::deque<std::shared_ptr<preset_voice>> preset_done;

    /// Preset voices decoded and streaming their chunks in real time.
    std::vector<std::shared_ptr<preset_voice>> preset_streams;

    /// The scripts this room holds and the one playback it can run; host
    /// library scripts read from the host's library, while uploaded snapshots
    /// resolve their files from their own extracted store.
    std::vector<server_script> scripts;

    struct server_script_playback script_playback;

    /// The next id a script voice takes; scripts own their own range so a voice
    /// never mixes with a preset or a synthesized utterance.
    std::uint32_t next_script_utterance = script_utterance_base;

    /// Counts the script adds the room has seen, so a publish batch can tell
    /// whether its entry is still the one it was hashed for.
    std::uint32_t script_generation = 0;

    /// Script assets hashing on a worker; the main thread registers them in
    /// batch order, which keeps a script's catalog entries ordered.
    std::mutex script_publish_mutex;

    std::deque<script_publish_batch> script_publish_done;

    /// Host files hashing on a worker for publish_local_file; the main thread
    /// registers them in the room's catalog before the next update pass.
    std::mutex local_publish_mutex;

    std::deque<local_publish_result> local_publish_done;

    /// The per-room root uploaded snapshots extract under, removed with the
    /// room; empty until the first snapshot is prepared.
    std::string script_room_dir;

    /// Extracted snapshot libraries kept alive after their entries are
    /// removed, because a playback or a download may still read them.
    std::vector<std::shared_ptr<data::store>> script_stores;

    /// Snapshot archives extracting and hashing on a worker; the main thread
    /// registers their catalog files in completion order.
    std::mutex script_snapshot_mutex;

    std::deque<script_snapshot_result> script_snapshot_done;

    /// The last ScriptList broadcast, so the frame loop only sends a new list
    /// when some row's uploaded, published or synced state changed.
    message_script_list script_list_sent{};

    /// This room plays with its own role list instead of each player's.
    bool host_characters = false;

    /// The room admits players: the host reached the role cards, or a served
    /// room finished preparing. Before that only the local client may connect
    /// so the host can fill the room before the first guest appears.
    bool room_open = false;

    bool music_clock_running = false;
    bool room_dirty = false;
    bool has_thumbnail = false;
    bool script_list_valid = false;
};
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_SERVER_STATE_H
