#ifndef MANOTETE_GAME_NET_SERVER_STATE_ACCESSORS_H
#define MANOTETE_GAME_NET_SERVER_STATE_ACCESSORS_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "manotete/game/item/item.h"
#include "manotete/game/net/boot_digests.h"
#include "manotete/game/net/server_bots.h"
#include "manotete/game/net/server_scripts.h"
#include "manotete/game/net/server_types.h"
#include "manotete/game/net/session.h"

namespace manotete::game::net {
class server_catalog;
class server_peers;
class server_roles;
class server_voice;
class server_scripts;
class server_bots;
class server_packet_io;

/// Owns the host-side room state blocks and exposes their field accessors.
class server_state_accessors {
  public:
    server_state_accessors();
    ~server_state_accessors();

    server_state_accessors(const server_state_accessors &) = delete;
    server_state_accessors &operator=(const server_state_accessors &) = delete;
    server_state_accessors(server_state_accessors &&) = delete;
    server_state_accessors &operator=(server_state_accessors &&) = delete;

    server_catalog &catalog_component();
    [[nodiscard]] const server_catalog &catalog_component() const;
    server_peers &peers_component();
    [[nodiscard]] const server_peers &peers_component() const;
    server_roles &roles_component();
    [[nodiscard]] const server_roles &roles_component() const;
    server_voice &voice_component();
    [[nodiscard]] const server_voice &voice_component() const;
    server_scripts &scripts_component();
    [[nodiscard]] const server_scripts &scripts_component() const;
    server_bots &bots_component();
    [[nodiscard]] const server_bots &bots_component() const;
    server_packet_io &packet_io_component();
    [[nodiscard]] const server_packet_io &packet_io_component() const;

    // Field accessors
    session *&owner();
    [[nodiscard]] session *const &owner() const;

    std::vector<server_catalog_entry> &catalog();
    [[nodiscard]] const std::vector<server_catalog_entry> &catalog() const;

    std::vector<server_resource> &resources();
    [[nodiscard]] const std::vector<server_resource> &resources() const;

    std::vector<server_peer> &peers();
    [[nodiscard]] const std::vector<server_peer> &peers() const;

    std::vector<server_bot> &bots();
    [[nodiscard]] const std::vector<server_bot> &bots() const;

    std::uint32_t &next_bot_id();
    [[nodiscard]] const std::uint32_t &next_bot_id() const;

    /// The next id a preset utterance takes; preset voices own the top half of
    /// the utterance range so the synthesizer never reuses one.
    std::uint32_t &next_preset_utterance();

    [[nodiscard]] const std::uint32_t &next_preset_utterance() const;

    /// The broadcast voices the bots are still waiting on, so a bot speaks only
    /// after the previous utterance's audio really drained instead of after a
    /// text estimate of its length.
    std::vector<server_voice_stream> &voice_streams();

    [[nodiscard]] const std::vector<server_voice_stream> &voice_streams() const;

    /// The send buffer every broadcast voice chunk is built in: the network
    /// layer copies a packet before `send` returns, so one vector serves every
    /// chunk of a frame and only grows when a chunk needs more than it holds.
    std::vector<std::uint8_t> &voice_buffer();

    [[nodiscard]] const std::vector<std::uint8_t> &voice_buffer() const;

    /// The scratch buffer every streamed download chunk is framed in, kept for
    /// the room like the voice buffer instead of a fresh sixteen-kilobyte stack
    /// array per pass.
    std::vector<std::uint8_t> &download_buffer();

    [[nodiscard]] const std::vector<std::uint8_t> &download_buffer() const;

    /// The buffer every room snapshot is encoded into: the broadcast runs at
    /// the merge cadence, so one growing vector serves the whole serving life
    /// instead of allocating a packet per frame.
    std::vector<std::uint8_t> &room_packet();

    [[nodiscard]] const std::vector<std::uint8_t> &room_packet() const;

    /// The scratch packet every catalog batch is encoded into, reused instead
    /// of building a fresh vector for each peer and each published row.
    std::vector<std::uint8_t> &catalog_packet();

    [[nodiscard]] const std::vector<std::uint8_t> &catalog_packet() const;

    /// The rows one catalog batch is assembled in before encoding, kept on the
    /// room so sending a catalog needs no per-call batch allocation.
    std::array<message_catalog_entry, catalog_batch_limit> &catalog_batch();

    [[nodiscard]] const std::array<message_catalog_entry, catalog_batch_limit> &
    catalog_batch() const;

    /// The scratch packet a role's history restore is encoded into; the send
    /// copies the bytes before it returns, so one buffer serves every restore.
    std::vector<std::uint8_t> &history_buffer();

    [[nodiscard]] const std::vector<std::uint8_t> &history_buffer() const;

    /// The standing presences rebuilt in place for the shared standing rules;
    /// joining and leaving run on every move and command, so the room reuses
    /// one vector instead of allocating a room list per call.
    std::vector<message_player> &standing_buffer();

    [[nodiscard]] const std::vector<message_player> &standing_buffer() const;

    /// The open read handles of the files the room is streaming, keyed by path:
    /// reopening a cached file per chunk let the open cost dominate an
    /// eight-megabyte resource, and two peers asking for the same file share
    /// one handle because every read seeks before it reads.
    std::unordered_map<std::string,
                       std::unique_ptr<engine::platform::file::stream>> &
    stream_handles();

    [[nodiscard]] const std::unordered_map<
        std::string, std::unique_ptr<engine::platform::file::stream>> &
    stream_handles() const;

    /// Bytes the room reserves across every partial upload right now; a file
    /// is reserved before its provider is asked, so a second provider cannot
    /// claim the budget the first one's buffer needs.
    std::size_t &upload_bytes();

    [[nodiscard]] const std::size_t &upload_bytes() const;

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

    std::array<std::uint64_t, max_scenes> &cooldown_until();

    [[nodiscard]] const std::array<std::uint64_t, max_scenes> &
    cooldown_until() const;

    std::vector<server_role> &roles();
    [[nodiscard]] const std::vector<server_role> &roles() const;

    /// The global playlist ordinal the room is currently playing, with the
    /// tick it started at; the host owns it because only the host's tracks
    /// reach their end.
    std::uint32_t &music_index();

    [[nodiscard]] const std::uint32_t &music_index() const;

    /// Counts the CatalogState reports the room processed; a script publish
    /// ticket is the value at the moment its files were registered.
    std::uint32_t &catalog_state_seq();

    [[nodiscard]] const std::uint32_t &catalog_state_seq() const;

    std::uint64_t &music_started_ticks();
    [[nodiscard]] const std::uint64_t &music_started_ticks() const;

    std::uint64_t &music_length_ms();
    [[nodiscard]] const std::uint64_t &music_length_ms() const;

    std::uint64_t &music_probe_token();
    [[nodiscard]] const std::uint64_t &music_probe_token() const;

    /// The length probe in flight and the ticks of the last playlist retry;
    /// both belong to the room, so a second room in the same process starts
    /// without inheriting the first one's pending answer.
    music_length_probe &music_probe();

    [[nodiscard]] const music_length_probe &music_probe() const;

    std::uint64_t &music_retry_ticks();
    [[nodiscard]] const std::uint64_t &music_retry_ticks() const;

    /// The last time the log reported an unavailable resource a peer asked for;
    /// a client repeats its request until the transfer starts, so one line per
    /// interval says the same thing without flooding the log.
    std::uint64_t &need_warn_ticks();

    [[nodiscard]] const std::uint64_t &need_warn_ticks() const;

    /// The last time the log reported a cached file that could not be read; a
    /// client retries that transfer, so the warning follows the same interval
    /// instead of repeating every retry.
    std::uint64_t &read_warn_ticks();

    [[nodiscard]] const std::uint64_t &read_warn_ticks() const;

    /// The last time the log reported why a peer is still held outside.
    std::uint64_t &accept_log_ticks();

    [[nodiscard]] const std::uint64_t &accept_log_ticks() const;

    /// The last time the room pruned unreferenced resources.
    std::uint64_t &reclaim_ticks();

    [[nodiscard]] const std::uint64_t &reclaim_ticks() const;

    /// The last time the room logged its memory figures.
    std::uint64_t &memory_log_ticks();

    [[nodiscard]] const std::uint64_t &memory_log_ticks() const;

    std::uint64_t &ping_ticks();
    [[nodiscard]] const std::uint64_t &ping_ticks() const;

    /// Room-snapshot broadcast scheduling: every update frame numbers itself,
    /// and a broadcast that finds the frame already flushed defers a merged
    /// snapshot to the next interval instead of shipping another full state.
    /// The first event of a frame still ships on the spot.
    std::uint64_t &room_frame();

    [[nodiscard]] const std::uint64_t &room_frame() const;

    std::uint64_t &room_flushed_frame();
    [[nodiscard]] const std::uint64_t &room_flushed_frame() const;

    std::uint64_t &room_broadcast_ticks();
    [[nodiscard]] const std::uint64_t &room_broadcast_ticks() const;

    /// Catalog and resource rows remembered from the last lookup, the way the
    /// client mirrors the room's catalog: re-scanning a table the size of a
    /// whole library once per offered file made every catalog burst quadratic.
    /// Rows shift when a peer's rows are pruned, so a recording only counts
    /// while its row still matches the key, and those two bulk removals
    /// rebuild the tables outright.
    std::unordered_map<std::string, std::size_t> &catalog_rows();

    [[nodiscard]] std::unordered_map<std::string, std::size_t> &
    catalog_rows() const;

    std::unordered_map<std::string, std::size_t> &resource_rows();

    [[nodiscard]] std::unordered_map<std::string, std::size_t> &
    resource_rows() const;

    std::array<std::uint8_t, hash_size> &thumbnail_hash();

    [[nodiscard]] const std::array<std::uint8_t, hash_size> &
    thumbnail_hash() const;

    std::mutex &reads_mutex();
    [[nodiscard]] const std::mutex &reads_mutex() const;

    std::vector<std::shared_ptr<resource_read>> &reads_done();

    [[nodiscard]] const std::vector<std::shared_ptr<resource_read>> &
    reads_done() const;

    std::vector<std::shared_ptr<resource_read>> &reads_running();

    [[nodiscard]] const std::vector<std::shared_ptr<resource_read>> &
    reads_running() const;

    /// Bot-published host files hashed on a worker; the server thread registers
    /// them in batch order before the next admission pass.
    std::mutex &bot_publish_mutex();

    [[nodiscard]] const std::mutex &bot_publish_mutex() const;

    std::deque<bot_publish_batch> &bot_publish_done();
    [[nodiscard]] const std::deque<bot_publish_batch> &bot_publish_done() const;

    /// Guards `preset_pending` and `preset_done`; the decode workers push, the
    /// main thread drains.
    std::mutex &preset_mutex();

    [[nodiscard]] const std::mutex &preset_mutex() const;

    /// Preset voices decoding on a worker; a speaker keeps at most one.
    std::vector<std::shared_ptr<preset_voice>> &preset_pending();

    [[nodiscard]] const std::vector<std::shared_ptr<preset_voice>> &
    preset_pending() const;

    std::deque<std::shared_ptr<preset_voice>> &preset_done();

    [[nodiscard]] const std::deque<std::shared_ptr<preset_voice>> &
    preset_done() const;

    /// Preset voices decoded and streaming their chunks in real time.
    std::vector<std::shared_ptr<preset_voice>> &preset_streams();

    [[nodiscard]] const std::vector<std::shared_ptr<preset_voice>> &
    preset_streams() const;

    /// The scripts this room holds and the one playback it can run; host
    /// library scripts read from the host's library, while uploaded snapshots
    /// resolve their files from their own extracted store.
    std::vector<server_script> &scripts();

    [[nodiscard]] const std::vector<server_script> &scripts() const;

    struct server_script_playback &script_playback();
    [[nodiscard]] const struct server_script_playback &script_playback() const;

    /// The next id a script voice takes; scripts own their own range so a voice
    /// never mixes with a preset or a synthesized utterance.
    std::uint32_t &next_script_utterance();

    [[nodiscard]] const std::uint32_t &next_script_utterance() const;

    /// Counts the script adds the room has seen, so a publish batch can tell
    /// whether its entry is still the one it was hashed for.
    std::uint32_t &script_generation();

    [[nodiscard]] const std::uint32_t &script_generation() const;

    /// Script assets hashing on a worker; the main thread registers them in
    /// batch order, which keeps a script's catalog entries ordered.
    std::mutex &script_publish_mutex();

    [[nodiscard]] const std::mutex &script_publish_mutex() const;

    std::deque<script_publish_batch> &script_publish_done();

    [[nodiscard]] const std::deque<script_publish_batch> &
    script_publish_done() const;

    /// Host files hashing on a worker for publish_local_file; the main thread
    /// registers them in the room's catalog before the next update pass.
    std::mutex &local_publish_mutex();

    [[nodiscard]] const std::mutex &local_publish_mutex() const;

    std::deque<local_publish_result> &local_publish_done();

    [[nodiscard]] const std::deque<local_publish_result> &
    local_publish_done() const;

    /// The per-room root uploaded snapshots extract under, removed with the
    /// room; empty until the first snapshot is prepared.
    std::string &script_room_dir();

    [[nodiscard]] const std::string &script_room_dir() const;

    /// Extracted snapshot libraries kept alive after their entries are
    /// removed, because a playback or a download may still read them.
    std::vector<std::shared_ptr<data::store>> &script_stores();

    [[nodiscard]] const std::vector<std::shared_ptr<data::store>> &
    script_stores() const;

    /// Snapshot archives extracting and hashing on a worker; the main thread
    /// registers their catalog files in completion order.
    std::mutex &script_snapshot_mutex();

    [[nodiscard]] const std::mutex &script_snapshot_mutex() const;

    std::deque<script_snapshot_result> &script_snapshot_done();

    [[nodiscard]] const std::deque<script_snapshot_result> &
    script_snapshot_done() const;

    /// The last ScriptList broadcast, so the frame loop only sends a new list
    /// when some row's uploaded, published or synced state changed.
    message_script_list &script_list_sent();

    [[nodiscard]] const message_script_list &script_list_sent() const;

    /// This room plays with its own role list instead of each player's.
    bool &host_characters();

    [[nodiscard]] const bool &host_characters() const;

    /// The room admits players: the host reached the role cards, or a served
    /// room finished preparing. Before that only the local client may connect
    /// so the host can fill the room before the first guest appears.
    bool &room_open();

    [[nodiscard]] const bool &room_open() const;

    bool &music_clock_running();
    [[nodiscard]] const bool &music_clock_running() const;

    bool &room_dirty();
    [[nodiscard]] const bool &room_dirty() const;

    bool &has_thumbnail();
    [[nodiscard]] const bool &has_thumbnail() const;

    bool &script_list_valid();
    [[nodiscard]] const bool &script_list_valid() const;

    /// Authoritative item state, pending admin edit and reconnect scene memory.
    server_item_state &item_state();

    [[nodiscard]] const server_item_state &item_state() const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_SERVER_STATE_ACCESSORS_H
