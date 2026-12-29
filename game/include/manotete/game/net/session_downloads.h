#ifndef MANO_GAME_NET_SESSION_DOWNLOADS_H
#define MANO_GAME_NET_SESSION_DOWNLOADS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/game/net/session.h"

/// @return True when `index` names one of this session's preview resources.
bool mano_session_downloads_is_preview(const mano_session_t *session,
                                       size_t index);

/// @return Index of the currently active resource download, or -1.
int mano_session_downloads_active(const mano_session_t *session);

/// @return True when a ResourceNeed for `hash` is already outstanding.
bool mano_session_downloads_need_pending(const mano_session_t *session,
                                         const uint8_t hash[MANO_HASH_SIZE]);

/// Drops needs that have been answered and caps the outstanding list.
void mano_session_downloads_prune(mano_session_t *session);

/// Repeats unanswered needs after the retry interval.
void mano_session_downloads_retry(mano_session_t *session, uint64_t now);

/// Matches new catalog rows against the local library, adding owned entries.
void mano_session_downloads_resolve_library(mano_session_t *session);

/// Sends ResourceNeed messages for missing catalog entries.
void mano_session_downloads_request(mano_session_t *session, bool preview_only);

/// Reports the missing count back to the server when the catalog changes.
void mano_session_downloads_report_state(mano_session_t *session);

#endif // MANO_GAME_NET_SESSION_DOWNLOADS_H
