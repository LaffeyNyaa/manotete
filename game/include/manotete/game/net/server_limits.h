#ifndef MANO_GAME_NET_SERVER_LIMITS_H
#define MANO_GAME_NET_SERVER_LIMITS_H

#include <stddef.h>
#include <stdint.h>

/// Chunks streamed to all peers in one frame.
#define MANO_SERVER_CHUNKS_PER_FRAME 24U

/// Per-player scene chat cooldown in milliseconds.
#define MANO_SERVER_CHAT_COOLDOWN_MS 5000ULL

/// Outbound queue window per peer, bounding transport memory in flight.
#define MANO_SERVER_SEND_WINDOW_BYTES (512U * 1024U)

/// Backlog at which whole-room snapshots pause for a stalled peer.
#define MANO_SERVER_SNAPSHOT_BACKLOG_BYTES (2U * MANO_SERVER_SEND_WINDOW_BYTES)

/// Grace window for repeated ResourceNeed requests for a just-queued transfer.
#define MANO_SERVER_NEED_GRACE_MS 3000ULL

/// Recently queued transfers remembered per peer.
#define MANO_SERVER_RECENT_TRANSFER_LIMIT 8U

/// Global and per-owner caps on catalog rows.
#define MANO_SERVER_CATALOG_LIMIT 4096U
#define MANO_SERVER_CATALOG_LIMIT_PER_PEER 512U
#define MANO_SERVER_OFFER_BURST_LIMIT MANO_SERVER_CATALOG_LIMIT_PER_PEER

/// Global bytes reserved for partial uploads across all providers.
#define MANO_SERVER_UPLOAD_BUDGET_BYTES (64U * 1024U * 1024U)

/// Intervals for pruning unused resources and logging the resident footprint.
#define MANO_SERVER_RECLAIM_INTERVAL_MS 1000ULL
#define MANO_SERVER_MEMORY_LOG_INTERVAL_MS (5ULL * 60ULL * 1000ULL)

/// Bounds on concurrent disk reads and per-peer reads.
#define MANO_SERVER_READS_IN_FLIGHT_LIMIT 8U
#define MANO_SERVER_READS_PER_PEER_LIMIT 2U

/// Heartbeat, kick, handshake and query-drop timings.
#define MANO_SERVER_PING_INTERVAL_MS 5000ULL
#define MANO_SERVER_KICK_DELAY_MS 200ULL
#define MANO_SERVER_HANDSHAKE_TIMEOUT_MS 10000ULL
#define MANO_SERVER_QUERY_DROP_DELAY_MS 1000U
#define MANO_SERVER_PING_TIMEOUT_MS 15000ULL

/// Maximum presences standing together, and repeat accept-log interval.
#define MANO_SERVER_MAX_GROUP 3U
#define MANO_SERVER_ACCEPT_LOG_INTERVAL_MS 5000ULL

/// Upload watchdog and role history retention.
#define MANO_SERVER_UPLOAD_TIMEOUT_MS 10000ULL
#define MANO_SERVER_HISTORY_LIMIT 200U
#define MANO_LOBBY_VIEWER_SLOTS 8U

/// Minimum gap between two room-wide state changes from one peer and between
/// two whole-room snapshot broadcasts.
#define MANO_SERVER_STATE_CHANGE_INTERVAL_MS 100ULL
#define MANO_SERVER_ROOM_BROADCAST_INTERVAL_MS 100ULL

/// Bounds on tracked broadcast voice streams.
#define MANO_SERVER_VOICE_STREAM_LIMIT 64U
#define MANO_SERVER_VOICE_START_TIMEOUT_MS 8000ULL
#define MANO_SERVER_VOICE_STALL_MS 500ULL
#define MANO_SERVER_VOICE_TAIL_MARGIN_MS 200ULL

/// Backoff for polling a resource file that is not on disk yet.
#define MANO_SERVER_RESOURCE_CHECK_INTERVAL_MS 1000U
#define MANO_SERVER_RESOURCE_CHECK_MAX_MS 8000U

/// Reserved player-id and utterance ranges.
#define MANO_VIRTUAL_ROLE_ID_BASE 0x80000000U
#define MANO_PRESET_UTTERANCE_BASE 0x80000000U
#define MANO_PRESET_VOICE_CHUNK_MS 20U
#define MANO_PRESET_VOICE_CATCH_UP_CHUNKS 2U

/// Admin login backoff: free attempts, then doubling wait up to a ceiling.
#define MANO_SERVER_ADMIN_ATTEMPT_FREE 3U
#define MANO_SERVER_ADMIN_BACKOFF_BASE_MS 1000ULL
#define MANO_SERVER_ADMIN_BACKOFF_MAX_MS 60000ULL

#endif // MANO_GAME_NET_SERVER_LIMITS_H
