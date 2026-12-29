#ifndef MANO_GAME_NET_SESSION_MESSAGES_CATALOG_H
#define MANO_GAME_NET_SESSION_MESSAGES_CATALOG_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/game/net/session.h"

/// Applies a decoded catalog batch to the client's resource store.
void mano_session_apply_catalog_batch(mano_session_t *session, const void *data,
                                      size_t size);

/// Applies `MANO_MSG_CATALOG_END`.
void mano_session_apply_catalog_end(mano_session_t *session);

/// Applies `MANO_MSG_CATALOG_REMOVE`.
void mano_session_apply_catalog_remove(mano_session_t *session,
                                       const void *data, size_t size);

/// Applies `MANO_MSG_UPLOAD_REQUEST`, queueing the verified file for upload.
void mano_session_apply_upload_request(mano_session_t *session,
                                       const void *data, size_t size);

/// Applies `MANO_MSG_UPLOAD_DONE`.
void mano_session_apply_upload_done(mano_session_t *session, const void *data,
                                    size_t size);

/// Applies `MANO_MSG_RESOURCE_READY`.
void mano_session_apply_resource_ready(mano_session_t *session,
                                       const void *data, size_t size);

/// Applies `MANO_MSG_RESOURCE_PART`.
void mano_session_apply_resource_part(mano_session_t *session, const void *data,
                                      size_t size);

#endif // MANO_GAME_NET_SESSION_MESSAGES_CATALOG_H
