#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/core/task.h"
#include "manotete/game/data/model.h"
#include "manotete/game/net/boot_digests.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/script_host.h"
#include "manotete/game/net/server_bots.h"
#include "manotete/game/net/session.h"

namespace manotete::game::net {

inline constexpr std::uint32_t server_chunks_per_frame = 24;
inline constexpr std::uint32_t server_chat_cooldown_ms = 5000;

/** Bytes one peer may hold queued in ENet before the room pauses its transfers
    for that frame: the window bounds data in flight, not the queued commands a
    fast sender builds up behind it. */
inline constexpr std::size_t server_send_window_bytes = 512 * 1024;

/** How long a repeated ResourceNeed for a file the room just queued is ignored;
    the client repeats its request until the first chunk arrives, and a repeat
    must not start the same transfer a second time. */
inline constexpr std::uint64_t server_need_grace_ms = 3000;

/** How many recently queued files one peer remembers for that grace window. */
inline constexpr std::size_t server_recent_transfer_limit = 8;

/** The most partial-upload bytes the room reserves across all providers at
    once; a request reserves a whole file up front, so one global budget
    replaces a per-file buffer that could grow to the peer count. */
inline constexpr std::size_t server_upload_budget_bytes = 64 * 1024 * 1024;

/** How often the room prunes resources nothing references any more. */
inline constexpr std::uint64_t server_reclaim_interval_ms = 1000;

/** How often the room logs its memory figures; a long-running host is watched
    for growth without a per-frame record. */
inline constexpr std::uint64_t server_memory_log_interval_ms = 5 * 60 * 1000;

/** How many file reads the room runs at once, so the worker pool stays bounded
    while several peers sync at the same time. */
inline constexpr std::size_t server_reads_in_flight_limit = 8;

/** How many of those reads one peer may own, so one client cannot fill the
    whole pool. */
inline constexpr std::size_t server_reads_per_peer_limit = 2;

inline constexpr std::uint64_t server_ping_interval_ms = 5000;
inline constexpr std::uint64_t server_kick_delay_ms = 200;

/** How long a probe peer is kept after its query is answered: the reply drains
    on its own way and the peer is gone before it could ever look like a client
    that merely stopped talking. */
inline constexpr std::uint32_t server_query_drop_delay_ms = 1000;

/** How long a peer may leave a ping unanswered before the room drops it: a
    zombie connection otherwise keeps its slot and its transfers forever. */
inline constexpr std::uint64_t server_ping_timeout_ms = 15000;

inline constexpr std::uint32_t server_max_group = 3;

/** How often the host repeats in the log why a peer has not entered yet. */
inline constexpr std::uint64_t server_accept_log_interval_ms = 5000;

/** How long a provider may leave an upload without delivering a chunk before
    the room drops the partial bytes and asks again; a stalled transfer must not
    keep a file unavailable for the whole room forever. */
inline constexpr std::uint64_t server_upload_timeout_ms = 10000;

/** Ids at or above this belong to a room-owned role presence instead of a
    connected peer. */
inline constexpr std::uint32_t virtual_role_id_base = 0x80000000u;

/** Preset utterances take ids from the top of the range, so a recorded preset
    voice never reuses an id the speech synthesizer queued for the same room. */
inline constexpr std::uint32_t preset_utterance_base = 0x80000000u;

/** How much audio one paced preset chunk carries: the room sends a recorded
    preset voice at the clip's own pace instead of as fast as it can. */
inline constexpr std::uint32_t preset_voice_chunk_ms = 20;

/** How many chunks one update may send to catch up after a slow frame without
    flooding a client on a longer stall. */
inline constexpr std::uint32_t preset_voice_catch_up_chunks = 2;

/** How many lines a unique role keeps on the host for its next player. Both
    host memory and a bot's context grow with this: a computer player taking
    over the role reads the history whole, and RoleHistory restore draws from
    the same store, so the cap stays lean. */
inline constexpr std::size_t server_history_limit = 200;

/** How many connections the server keeps besides its player capacity. A peer
    counts only once it enters the room, so players who are still on the join
    screen need a connection of their own to wait for a free slot. */
inline constexpr std::size_t lobby_viewer_slots = 8;

/** Whether reserving one more whole file of `bytes` still fits the room's
    buffer budget; the subtraction keeps a `used` near the type's maximum from
    wrapping the sum into a false positive. */
inline bool upload_budget_fits(std::size_t used, std::size_t bytes) {
    return bytes <= server_upload_budget_bytes &&
           used <= server_upload_budget_bytes - bytes;
}

/** The shortest gap between two room-wide state changes one peer may publish.
    Every expression, standing, scene-move or observer-teleport change makes
    the room broadcast its whole snapshot to every peer, so the cheapest way to
    keep one client from multiplying that traffic is to drop the extras. */
inline constexpr std::uint64_t server_state_change_interval_ms = 100;

/** Records `now` and reports whether this state change may be applied: the
    first always may, a repeat after a full interval may, and anything inside
    the window is dropped. */
inline bool state_change_due(std::uint64_t &last_ticks, std::uint64_t now) {
    if (last_ticks != 0 && now - last_ticks < server_state_change_interval_ms) {
        return false;
    }

    last_ticks = now;
    return true;
}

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

    /** The peer whose upload currently fills `incoming`, or zero while nothing
        arrives; providers upload in parallel, so every resource names its own
        sender instead of the room keeping one global transfer. */
    std::uint32_t uploading_peer = 0;

    /** Whether the room already told its peers these bytes are ready, so the
        notice goes out once instead of on every frame that keeps them. */
    bool announced = false;

    std::vector<std::uint8_t> incoming;
    std::uint32_t incoming_chunks = 0;
    std::uint32_t incoming_chunk_count = 0;

    /** Bytes this resource reserves from the room's upload budget; the room
        reserves the whole file when it asks a provider for it, so the buffer
        it later fills cannot fail to fit, and both are released together. */
    std::size_t incoming_accounted = 0;
};

/** One file the room streams to a peer. Several run at once, interleaved a
    chunk at a time, so a large file never blocks the rest of a catalog; every
    chunk is read from the catalogued cached file when it is sent, so a queued
    transfer holds a path instead of the file's bytes. */
struct server_transfer {
    std::array<std::uint8_t, hash_size> hash{};
    std::string path;
    std::uint32_t size = 0;
    std::uint32_t index = 0;
    std::uint32_t chunk_count = 0;
};

/** One file the room recently queued for a peer, so a repeated need from that
    peer is ignored until the first transfer's chunks can reach it. */
struct server_sent_transfer {
    std::array<std::uint8_t, hash_size> hash{};
    std::uint64_t ticks = 0;
};

/** Whether `sent` already records `hash` inside the need grace window, so the
    client's repeat request does not start the same file a second time. */
bool transfer_recent_match(const server_sent_transfer &sent,
                           const std::uint8_t hash[hash_size],
                           std::uint64_t now);

struct server_peer {
    std::uint32_t id = 0;
    bool hello = false;

    /** This peer entered the room through the join screen, so it counts as a
        player in every room snapshot and against the capacity. */
    bool joined = false;

    bool entered = false;
    bool ready = false;
    bool ingame = false;
    bool admin = false;
    bool observer = false;
    bool manifest_done = false;
    bool uploads_complete = false;
    std::uint32_t missing = 0;
    std::uint64_t ping_sent = 0;
    std::uint32_t ping_token = 0;
    std::uint64_t disconnect_at = 0;

    /** The last room-wide state change this peer published, so a flood of
        expression, standing or scene commands is throttled instead of
        broadcasting a snapshot per command to every peer. */
    std::uint64_t state_change_ticks = 0;

    /** When this peer started waiting for its voice print; zero once it is in
        the room. */
    std::uint64_t voice_gate_ticks = 0;

    /** The wait status last sent to this client, so an unchanged one is not
        repeated on every server update. */
    bool wait_sent = false;

    accept_wait wait_reason = accept_wait::None;
    std::uint32_t wait_player = 0;
    std::uint32_t wait_missing = 0;

    message_player info{};

    /** The files this peer is receiving right now; several run at once so a
        large file never holds back the rest of its catalog. */
    std::vector<server_transfer> transfers;

    /** Files the room queued for this peer lately, so a ResourceNeed it repeats
        before seeing the first chunks does not queue the same file twice. */
    std::array<server_sent_transfer, server_recent_transfer_limit>
        recent_transfers{};

    std::uint8_t recent_transfer_cursor = 0;

    /** Whether the room currently asks this peer for one resource's bytes.
        Several providers upload at once, but each sends one file at a time so
        its disk never has to serve several reads at once. */
    bool uploading = false;

    std::array<std::uint8_t, hash_size> uploading_hash{};

    /** When the room last asked this peer for the file it is uploading. */
    std::uint64_t upload_ticks = 0;

    /** When the last chunk of that file arrived; the watchdog drops a transfer
        that made no progress for `server_upload_timeout_ms`, so a dead provider
        cannot keep the file unavailable for everyone else. */
    std::uint64_t upload_progress_ticks = 0;

    std::array<std::uint8_t, hash_size> pending_hash{};
};

/** A resource file whose bytes are being read and re-verified on a worker
    thread; only bytes that still hash to the requested digest are sent. The
    worker leaves the verified size only, and the sender streams the file from
    `path` afterwards, so no whole-file buffer crosses the thread boundary. */
struct resource_read {
    std::uint32_t peer = 0;
    std::array<std::uint8_t, hash_size> hash{};
    std::array<std::uint8_t, hash_size> actual{};
    std::string rel;
    std::string path;
    std::uint32_t size = 0;
    bool matched = false;
};

/** One line of a unique role's conversation, retained on the host. `bot`
    travels with the line so a new player can annotate a computer player's
    utterance in the history panel without the retained text changing. */
struct server_history_line {
    std::string name;
    std::string text;
    std::array<std::uint8_t, 3> color{};
    bool bot = false;

    /** Whether the room queued a voice for this utterance; a restored line
        carries only the flag, never an utterance id. */
    bool voiced = false;

    /** Whether that voice came from a character preset, which carries no
        AI-generated annotation. */
    bool preset_voiced = false;
};

/** One file a host-library bot's character references, read and hashed on a
    worker so adding the bot never hashes on the frame loop. `ok` is false when
    the file was missing, too large or unreadable, which matches a synchronous
    publish failure. */
struct bot_publish_file {
    resource_kind kind = resource_kind::MapJson;
    std::string rel;
    std::string path;
    std::uint32_t size = 0;
    std::array<std::uint8_t, hash_size> digest{};
    bool ok = false;
};

/** A whole character's files hashed as one worker job, so the queue preserves
    the order a synchronous publish produced and the character.json gates the
    rest. */
struct bot_publish_batch {
    std::vector<bot_publish_file> files;
};

/** A playable role the room provides. A unique role keeps a room-owned
    presence in the map so its position and history outlive its player. */
struct server_role {
    std::string character_id;
    std::string name;
    std::array<std::uint8_t, 3> color{};
    std::array<std::uint8_t, hash_size> preview{};
    bool has_preview = false;
    bool unique = false;

    /** The peer playing this role; zero while nobody is, and always zero for a
     * shared role. */
    std::uint32_t holder = 0;

    /** The id this role's room-owned presence is listed under. */
    std::uint32_t virtual_id = 0;

    message_player info{};
    std::vector<server_history_line> history;
};

/** One preset voice the room streams: the file is decoded on a worker, then the
    main thread broadcasts its PCM chunks at the clip's own pace, so a recorded
    preset voice follows the ordinary voice path and its history replay. */
struct preset_voice {
    std::uint32_t speaker = 0;
    std::int32_t scene = -1;
    std::uint32_t utterance = 0;
    std::uint32_t sample_rate = 0;
    std::vector<std::int16_t> samples;
    std::size_t next_frame = 0;
    std::uint64_t next_ticks = 0;

    /** Set when the file could not be decoded; the room publishes no audio for
        the utterance, which already carries its text. */
    bool failed = false;

    /** Set under `preset_mutex` when a newer utterance replaced this voice
        while it decoded, so the worker that already passed its liveness check
        drops the late result instead of streaming it over the replacement. */
    bool cancelled = false;
};

/** How many broadcast voice streams the room tracks while the bots wait on
    them; an utterance leaves the table once its projected playback is long
    past, so a bounded table suffices. */
inline constexpr std::size_t server_voice_stream_limit = 64;

/** How long the tracker waits for a stream's first chunk before it counts the
    stream as dropped: the voice pipeline normally pushes a closing chunk even
    on failure, so a wait that outlives this can only hang on a lost stream. */
inline constexpr std::uint64_t server_voice_start_timeout_ms = 8000;

/** How long after the projected playback end a stream must stay silent without
    its closing chunk before the audio is considered drained anyway. */
inline constexpr std::uint64_t server_voice_stall_ms = 500;

/** The tail a bot leaves between the projected end of a voice and its own
    speech, so the client's audio buffer never still plays the last samples
    when the bot starts talking. */
inline constexpr std::uint64_t server_voice_tail_margin_ms = 200;

/** One broadcast voice stream as the bot scheduling sees it: the utterance id,
    its projected playback end (clients queue per speaker, so each chunk pushes
    the end forward by its own duration from the later of the old end and now)
    and the flags that let a stream resolve even when its closing chunk never
    arrives. */
struct server_voice_stream {
    std::uint32_t utterance = 0;
    std::uint32_t speaker = 0;
    std::int32_t scene = -1;
    std::uint64_t started_ticks = 0;
    std::uint64_t last_chunk_ticks = 0;
    std::uint64_t projected_end_ticks = 0;
    std::uint64_t finished_ticks = 0;
    bool chunk_seen = false;
    bool terminal_seen = false;
};

struct server_state {
    server_state(session &session, const boot_digests &digests);

    void send(std::uint32_t peer, msg type, const void *data, std::size_t size);

    void send_bulk(std::uint32_t peer, msg type, const void *data,
                   std::size_t size);

    void broadcast(msg type, const void *data, std::size_t size,
                   bool ingame_only);

    server_catalog_entry *catalog_add(const message_upload_offer &offer);
    server_resource *resource_find(const std::uint8_t hash[hash_size]);

    /** The same lookup for readers that only inspect the room, such as the
        bot membership's catalog checks. */
    const server_resource *
    resource_find(const std::uint8_t hash[hash_size]) const;

    server_resource *resource_ensure(const std::uint8_t hash[hash_size],
                                     std::uint32_t size, std::string_view rel);

    void service_uploads();
    void send_catalog(std::uint32_t peer_id);

    /** Tells every peer the room now holds these bytes, once per resource. */
    void announce_available(server_resource &resource);

    void handle_upload_part(server_peer &peer,
                            const message_resource_part &part,
                            std::size_t size);

    void handle_upload_done(server_peer &peer);

    void handle_resource_need(server_peer &peer,
                              const message_resource_need &need);

    void collect_reads();
    void update_downloads();

    /** Drops one resource's partial upload and the budget it charged, so every
        abandonment path releases the buffer's capacity as well. */
    void drop_incoming(server_resource &resource);

    /** Records a transfer the room just queued for a peer, so the peer's
        repeat need inside the grace window is recognized. */
    void remember_transfer(server_peer &peer,
                           const std::uint8_t hash[hash_size],
                           std::uint64_t now);

    /** Whether the room already queued this file for the peer inside the grace
        window. */
    bool transfer_recent(const server_peer &peer,
                         const std::uint8_t hash[hash_size],
                         std::uint64_t now) const;

    /** Drops resources nothing references any more; a room that synced files
        whose providers left must not hold every entry forever. Called only at
        points where no caller keeps a resource pointer. */
    void reclaim_resources();

    /** Logs resident, peak, peer, resource, upload and queued bytes, so a
        long-serving host shows when it grows; the platform reports nothing on
        Windows, where this returns silently. */
    void log_memory();

    session *owner = nullptr;
    std::vector<server_catalog_entry> catalog;
    std::vector<server_resource> resources;
    std::vector<server_peer> peers;
    std::vector<server_bot> bots;
    std::uint32_t next_bot_id = bot_player_id_base;

    /** The broadcast voices the bots are still waiting on, so a bot speaks only
        after the previous utterance's audio really drained instead of after a
        text estimate of its length. */
    std::vector<server_voice_stream> voice_streams;

    /** Bytes the room reserves across every partial upload right now; a file
        is reserved before its provider is asked, so a second provider cannot
        claim the budget the first one's buffer needs. */
    std::size_t upload_bytes = 0;

    /** The online chat model the room's brains call; empty when the room runs
        without computer players. */
    std::string bots_provider;

    std::string bots_model;
    std::string bots_key;

    /** One worker pool for the bots' model calls; the brains submit and poll
        their own completion slots. */
    std::unique_ptr<engine::core::task_pool> bot_tasks;

    std::array<std::uint64_t, max_scenes> cooldown_until{};
    std::vector<server_role> roles;

    /** This room plays with its own role list instead of each player's. */
    bool host_characters = false;

    /** The room admits players: the host reached the role cards, or a served
        room finished preparing. Before that only the local client may connect
        so the host can fill the room before the first guest appears. */
    bool room_open = false;

    /** The global playlist ordinal the room is currently playing, with the
        tick it started at; the host owns it because only the host's tracks
        reach their end. */
    std::uint32_t music_index = no_music_index;

    std::uint64_t music_started_ticks = 0;
    std::uint64_t music_length_ms = 0;
    std::uint64_t music_probe_token = 0;
    bool music_clock_running = false;

    /** The last time the log reported an unavailable resource a peer asked for;
        a client repeats its request until the transfer starts, so one line per
        interval says the same thing without flooding the log. */
    std::uint64_t need_warn_ticks = 0;

    /** The last time the log reported a cached file that could not be read; a
        client retries that transfer, so the warning follows the same interval
        instead of repeating every retry. */
    std::uint64_t read_warn_ticks = 0;

    /** The last time the log reported why a peer is still held outside. */
    std::uint64_t accept_log_ticks = 0;

    /** The last time the room pruned unreferenced resources. */
    std::uint64_t reclaim_ticks = 0;

    /** The last time the room logged its memory figures. */
    std::uint64_t memory_log_ticks = 0;

    std::uint64_t ping_ticks = 0;
    std::array<std::uint8_t, hash_size> thumbnail_hash{};
    bool has_thumbnail = false;
    std::mutex reads_mutex;
    std::vector<std::shared_ptr<resource_read>> reads_done;
    std::vector<std::shared_ptr<resource_read>> reads_running;

    /** Bot-published host files hashed on a worker; the server thread registers
        them in batch order before the next admission pass. */
    std::mutex bot_publish_mutex;

    std::deque<bot_publish_batch> bot_publish_done;

    /** Guards `preset_pending` and `preset_done`; the decode workers push, the
        main thread drains. */
    std::mutex preset_mutex;

    /** Preset voices decoding on a worker; a speaker keeps at most one. */
    std::vector<std::shared_ptr<preset_voice>> preset_pending;

    std::deque<std::shared_ptr<preset_voice>> preset_done;

    /** Preset voices decoded and streaming their chunks in real time. */
    std::vector<std::shared_ptr<preset_voice>> preset_streams;

    /** The next id a preset utterance takes; preset voices own the top half of
        the utterance range so the synthesizer never reuses one. */
    std::uint32_t next_preset_utterance = preset_utterance_base;

    /** The scripts this room holds and the one playback it can run; only the
        host reaches them, because it reads each document from its own script
        library when a script plays. */
    std::vector<server_script> scripts;

    struct server_script_playback script_playback;

    /** The next id a script voice takes; scripts own their own range so a voice
        never mixes with a preset or a synthesized utterance. */
    std::uint32_t next_script_utterance = script_utterance_base;

    /** Counts the script adds the room has seen, so a publish batch can tell
        whether its entry is still the one it was hashed for. */
    std::uint32_t script_generation = 0;

    /** Script assets hashing on a worker; the main thread registers them in
        batch order, which keeps a script's catalog entries ordered. */
    std::mutex script_publish_mutex;

    std::deque<script_publish_batch> script_publish_done;
};

std::unique_ptr<server_state> create(session &session,
                                     const boot_digests &digests);

void client_connected(server_state &state, std::uint32_t peer);
void client_disconnected(server_state &state, std::uint32_t peer);

void receive(server_state &state, std::uint32_t peer, std::uint32_t type,
             const void *data, std::size_t size);

void update(server_state &state);
void refresh_room(server_state &state);

/** Admits players to the room, which is what lets a guest stay connected; the
    host calls it when it reaches the role cards, a served room when it finished
    preparing, and repeating the call changes nothing. */
void open_room(server_state &state);

/** Tells every peer why the room is going away before the host drops them, so
    each client can name the reason instead of only reporting a lost
    connection; `reason_key` is a localization key, and closing a closed room
    changes nothing. */
void close_room(server_state &state, std::string_view reason_key);

/** Puts the global music clock on the room's current track. The host owns that
    clock because only its tracks are allowed to end, so the playlist advances
    nowhere else. */
void start_room_music(server_state &state);

/** Moves the global playlist on when the current track ended on the host. */
void advance_room_music(server_state &state);

/** Drops the global music clock when the room stops playing. */
void stop_room_music(server_state &state);

/** Puts the global playlist back on one track without moving past it, so the
    room's own music returns after a playback interrupted it. */
void resume_room_music(server_state &state, std::uint32_t index);

/** Reports one utterance's stage to the peers in the speaker's scene. */
void broadcast_voice_status(server_state &state, std::uint32_t speaker,
                            std::int32_t scene, voice_status_phase phase);

/** Sends EnterAccepted to every peer whose wait reason is None, and reports
    the explicit reason to every peer that still waits. A client leaves the
    loading screen as soon as its own reason is None. */
void try_accept(server_state &state);

/** Whether some client has entered but has not been let into the room yet. */
bool accept_pending(const server_state &state);

/** Reports a cooldown that applies to one peer's current scene. */
void send_cooldown(server_state &state, std::uint32_t peer_id,
                   std::int32_t scene);

/** Finds the peer with the given id, or nullptr when there is none. */
server_peer *peer_find(server_state &state, std::uint32_t id);

/** A peer pending its disconnect grace still counts as a room member. */
bool holds_slot(const server_peer &peer);

/** Returns the selected map from the local data directory. */
const data::map *server_map(const server_state &state);

/** Builds the room snapshot both a serving room's own client and a broadcast
    share, so every field and player is filled in exactly one place. */
message_room_state room_snapshot(const session &session_data,
                                 const server_state &state);

/** Sends the current room state to every peer holding a slot. */
void broadcast_room(server_state &state);

/** Removes the peer at `index` and cleans up everything it owned. */
void remove_peer(server_state &state, std::size_t index);

/** Writes one fully uploaded resource into the local cache and records its
    digest; the caller then releases the accumulated buffer, so the cache and
    the upload budget stay in step. */
bool write_resource(server_state &state, server_resource &resource);

/** The group identity of a room presence. */
std::uint32_t group_key(const message_player &player);

/** Counts the presences standing together in `scene`. */
std::uint32_t group_members(const server_state &state, std::uint32_t key,
                            std::int32_t scene);

/** The scene a player is dropped into when it enters the map. */
std::int32_t spawn_scene(const server_state &state);

/** Builds the room's role list from the host's prepared characters. */
void roles_build(server_state &state, const boot_digests &digests);

/** Sends the room's role list to one peer, or to everyone holding a slot. */
void roles_send(server_state &state, std::uint32_t peer_id);

void roles_broadcast(server_state &state);

/** The role with the given character id. */
server_role *role_find(server_state &state, std::string_view character_id);

/** The role a peer is currently playing. */
server_role *role_of_peer(server_state &state, std::uint32_t peer_id);

/** The role whose room-owned presence is listed under `id`. */
server_role *role_of_virtual(server_state &state, std::uint32_t id);

/** Binds a role to its new player, hands over its retained history and hides
    its presence. */
void roles_hold(server_state &state, server_role &role, server_peer &peer);

/** Lets go of a role and returns its presence to the map. */
void roles_release(server_state &state, server_role &role);

/** Keeps a unique role's presence where its player stands. */
void roles_mirror(server_state &state, const server_peer &peer);

/** Retains what a unique role's player says for its next player. */
void roles_remember(server_state &state, const server_peer &peer,
                    std::string_view text, bool voiced,
                    bool preset_voiced = false);

/** Appends the room-owned presences nobody plays to a room snapshot. */
void roles_fill_room(const server_state &state, message_room_state &room);

} // namespace manotete::game::net
