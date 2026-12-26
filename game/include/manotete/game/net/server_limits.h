#ifndef MANOTETE_GAME_NET_SERVER_LIMITS_H
#define MANOTETE_GAME_NET_SERVER_LIMITS_H

#include <cstddef>
#include <cstdint>

namespace manotete::game::net {
inline constexpr std::uint32_t server_chunks_per_frame = 24;
inline constexpr std::uint32_t server_chat_cooldown_ms = 5000;

/// Bytes one peer may hold queued in ENet before the room pauses its transfers
/// for that frame: the window bounds data in flight, not the queued commands a
/// fast sender builds up behind it.
inline constexpr std::size_t server_send_window_bytes = std::size_t{512} * 1024;

/// The backlog at which the room stops adding whole-room snapshots to one
/// peer's queue. Two download windows leave a legitimately downloading peer
/// (which sits near `server_send_window_bytes`) well clear, while a peer that
/// has stopped draining for the equivalent of two full windows can no longer
/// read what the room puts behind them: a snapshot is under 8 KiB and the merge
/// cadence caps it at ten a second, so reaching this from snapshots alone takes
/// minutes of not draining. The ceiling bounds the memory a stalled link pins;
/// the skipped snapshot is not lost, because the next one replaces the whole
/// picture and the drain pass ships it once the queue clears.
inline constexpr std::size_t server_snapshot_backlog_bytes =
    std::size_t{2} * server_send_window_bytes;

/// How long a repeated ResourceNeed for a file the room just queued is ignored;
/// the client repeats its request until the first chunk arrives, and a repeat
/// must not start the same transfer a second time.
inline constexpr std::uint64_t server_need_grace_ms = 3000;

/// How many recently queued files one peer remembers for that grace window.
inline constexpr std::size_t server_recent_transfer_limit = 8;

/// The most catalog rows the whole room holds. A room's characters, maps and
/// their scripts stay in the hundreds, so this ceiling leaves ample room while
/// stopping a client that offers endless rows from growing the table without
/// bound.
inline constexpr std::size_t server_catalog_limit = 4096;

/// The most catalog rows one owner may publish. One client's resource set is a
/// small part of the room's, so a fraction of the global ceiling keeps a single
/// offer stream from filling the table before anyone else gets a row.
inline constexpr std::size_t server_catalog_limit_per_peer = 512;

/// How many offers one peer may publish in its first burst. A joining client
/// ships its whole manifest back to back, and one owner may hold at most
/// `server_catalog_limit_per_peer` rows anyway, so the burst equals that
/// ceiling and no legitimate manifest is ever cut short.
inline constexpr std::size_t server_offer_burst_limit =
    server_catalog_limit_per_peer;

/// The most partial-upload bytes the room reserves across all providers at
/// once; a request reserves a whole file up front, so one global budget
/// replaces a per-file buffer that could grow to the peer count.
inline constexpr std::size_t server_upload_budget_bytes =
    std::size_t{64} * 1024 * 1024;

/// How often the room prunes resources nothing references any more.
inline constexpr std::uint64_t server_reclaim_interval_ms = 1000;

/// How often the room logs its memory figures; a long-running host is watched
/// for growth without a per-frame record.
inline constexpr std::uint64_t server_memory_log_interval_ms =
    std::uint64_t{5} * 60 * 1000;

/// How many file reads the room runs at once, so the worker pool stays bounded
/// while several peers sync at the same time.
inline constexpr std::size_t server_reads_in_flight_limit = 8;

/// How many of those reads one peer may own, so one client cannot fill the
/// whole pool.
inline constexpr std::size_t server_reads_per_peer_limit = 2;

inline constexpr std::uint64_t server_ping_interval_ms = 5000;
inline constexpr std::uint64_t server_kick_delay_ms = 200;

/// How long a fresh connection may stay silent before its Hello arrives: ten
/// seconds covers a handshake over a slow link, yet keeps a socket that never
/// says anything from holding its ENet slot instead of a player.
inline constexpr std::uint64_t server_handshake_timeout_ms = 10000;

/// How long a probe peer is kept after its query is answered: the reply drains
/// on its own way and the peer is gone before it could ever look like a client
/// that merely stopped talking.
inline constexpr std::uint32_t server_query_drop_delay_ms = 1000;

/// How long a peer may leave a ping unanswered before the room drops it: a
/// zombie connection otherwise keeps its slot and its transfers forever.
inline constexpr std::uint64_t server_ping_timeout_ms = 15000;

inline constexpr std::uint32_t server_max_group = 3;

/// How often the host repeats in the log why a peer has not entered yet.
inline constexpr std::uint64_t server_accept_log_interval_ms = 5000;

/// How long a provider may leave an upload without delivering a chunk before
/// the room drops the partial bytes and asks again; a stalled transfer must not
/// keep a file unavailable for the whole room forever.
inline constexpr std::uint64_t server_upload_timeout_ms = 10000;

/// Ids at or above this belong to a room-owned role presence instead of a
/// connected peer.
inline constexpr std::uint32_t virtual_role_id_base = 0x80000000U;

/// Preset utterances take ids from the top of the range, so a recorded preset
/// voice never reuses an id the speech synthesizer queued for the same room.
inline constexpr std::uint32_t preset_utterance_base = 0x80000000U;

/// How much audio one paced preset chunk carries: the room sends a recorded
/// preset voice at the clip's own pace instead of as fast as it can.
inline constexpr std::uint32_t preset_voice_chunk_ms = 20;

/// How many chunks one update may send to catch up after a slow frame without
/// flooding a client on a longer stall.
inline constexpr std::uint32_t preset_voice_catch_up_chunks = 2;

/// How many lines a unique role keeps on the host for its next player. Both
/// host memory and a bot's context grow with this: a computer player taking
/// over the role reads the history whole, and RoleHistory restore draws from
/// the same store, so the cap stays lean.
inline constexpr std::size_t server_history_limit = 200;

/// How many connections the server keeps besides its player capacity. A peer
/// counts only once it enters the room, so players who are still on the join
/// screen need a connection of their own to wait for a free slot.
inline constexpr std::size_t lobby_viewer_slots = 8;

/// The shortest gap between two room-wide state changes one peer may publish.
/// Every expression, standing, scene-move or observer-teleport change makes
/// the room broadcast its whole snapshot to every peer, so the cheapest way to
/// keep one client from multiplying that traffic is to drop the extras.
inline constexpr std::uint64_t server_state_change_interval_ms = 100;

/// How many broadcast voice streams the room tracks while the bots wait on
/// them; an utterance leaves the table once its projected playback is long
/// past, so a bounded table suffices.
inline constexpr std::size_t server_voice_stream_limit = 64;

/// How long the tracker waits for a stream's first chunk before it counts the
/// stream as dropped: the voice pipeline normally pushes a closing chunk even
/// on failure, so a wait that outlives this can only hang on a lost stream.
inline constexpr std::uint64_t server_voice_start_timeout_ms = 8000;

/// How long after the projected playback end a stream must stay silent without
/// its closing chunk before the audio is considered drained anyway.
inline constexpr std::uint64_t server_voice_stall_ms = 500;

/// The tail a bot leaves between the projected end of a voice and its own
/// speech, so the client's audio buffer never still plays the last samples
/// when the bot starts talking.
inline constexpr std::uint64_t server_voice_tail_margin_ms = 200;

/// How often the room re-checks one still-missing disk file it has already
/// looked for once, before the wait for it backs off.
inline constexpr std::uint32_t server_resource_check_interval_ms = 1000;

/// The ceiling of that backoff: a file dropped into the cache folder later is
/// still picked up, just slowly, while a bot that starts waiting on a resource
/// resets its row to the base interval.
inline constexpr std::uint32_t server_resource_check_max_ms = 8000;

/// The shortest gap between two room-state broadcasts. The first event of a
/// frame still ships immediately; everything the same frame adds afterwards —
/// and every client-command refresh — rides the next snapshot, which caps a
/// command flood at this rate instead of one full snapshot per message.
inline constexpr std::uint64_t server_room_broadcast_interval_ms = 100;

/// How many failed admin logins a peer may make before each further attempt
/// waits. A few free tries absorb a mistyped password while the backoff below
/// then slows a guessing loop far below a person's typing pace.
inline constexpr std::uint32_t server_admin_attempt_free = 3;

/// The first wait after the free attempts run out; every further failure
/// doubles it, so a scripted guesser stalls within a handful of tries.
inline constexpr std::uint64_t server_admin_backoff_base_ms = 1000;

/// The ceiling that wait doubles up to. Sixty seconds keeps a legitimately
/// mistyping admin from being locked out for long while still bounding a
/// brute-force attempt at a handful per minute.
inline constexpr std::uint64_t server_admin_backoff_max_ms = 60000;
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_SERVER_LIMITS_H
