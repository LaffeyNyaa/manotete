#include "manotete/game/net/session_scripts.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/script_host.h"
#include "manotete/game/net/session.h"
#include "manotete/game/net/session_context.h"
#include "manotete/game/net/session_messages.h"

const char *mano_session_script_error_key(uint8_t reason) {
    switch ((mano_script_error_t)reason) {
    case MANO_SCRIPT_ERROR_NOTADMIN:
        return "playScriptErrorNotAdmin";
    case MANO_SCRIPT_ERROR_DUPLICATENAME:
        return "playScriptErrorDuplicateName";
    case MANO_SCRIPT_ERROR_CAPACITY:
        return "playScriptErrorCapacity";
    case MANO_SCRIPT_ERROR_INVALIDNAME:
        return "playScriptErrorInvalidName";
    case MANO_SCRIPT_ERROR_INVALIDSNAPSHOT:
        return "playScriptErrorInvalidSnapshot";
    case MANO_SCRIPT_ERROR_SNAPSHOTMISSING:
        return "playScriptErrorSnapshotMissing";
    case MANO_SCRIPT_ERROR_SNAPSHOTINVALID:
        return "playScriptErrorSnapshotInvalid";
    case MANO_SCRIPT_ERROR_SNAPSHOTTOOLARGE:
        return "playScriptErrorSnapshotTooLarge";
    case MANO_SCRIPT_ERROR_NOTREADY:
        return "playScriptErrorNotReady";
    case MANO_SCRIPT_ERROR_ALREADYPLAYING:
        return "playScriptErrorAlreadyPlaying";
    case MANO_SCRIPT_ERROR_NOTFOUND:
        return "playScriptErrorNotFound";
    case MANO_SCRIPT_ERROR_STORAGEFAILED:
        return "playScriptErrorStorageFailed";
    case MANO_SCRIPT_ERROR_UPLOADFAILED:
        return "playScriptErrorUploadFailed";
    case MANO_SCRIPT_ERROR_NONE:
    default:
        return "playScriptUploadFailed";
    }
}

const char *mano_session_script_build_key(uint8_t status) {
    switch (status) {
    case 1U: /* FileTooLarge */
    case 2U: /* TooManyFiles */
    case 3U: /* TotalTooLarge */
        return "playScriptBuildTooLarge";
    default:
        return "playScriptBuildFailed";
    }
}

mano_pending_script_upload_t *
mano_session_scripts_pending_upload(mano_session_t *session, const char *name,
                                    size_t name_size) {
    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx == NULL || name == NULL) {
        return NULL;
    }

    for (size_t index = 0U; index < ctx->pending_script_uploads.count;
         ++index) {
        mano_pending_script_upload_t *row =
            &ctx->pending_script_uploads.items[index];

        if (row->name != NULL &&
            mano_net_text_equal(row->name, strlen(row->name), name,
                                name_size)) {
            return row;
        }
    }

    return NULL;
}

static bool mano_session_scripts_can_admin(mano_session_t *session) {
    const mano_session_context_t *ctx =
        (const mano_session_context_t *)mano_session_context(session);

    return ctx != NULL && ctx->admin_password != NULL && ctx->room != NULL &&
           ctx->room->admin_logged &&
           ctx->stage == (uint8_t)MANO_SESSION_STAGE_PLAYING;
}

void mano_session_scripts_submit_add(mano_session_t *session, const char *name,
                                     size_t name_size) {
    if (!mano_session_scripts_can_admin(session) || name == NULL ||
        name_size == 0U || name_size >= MANO_NET_NAME_CAPACITY) {
        return;
    }

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx->host) {
        if (ctx->server != NULL) {
            (void)mano_script_host_add((mano_server_state_t *)ctx->server, name,
                                       name_size, name, name_size, 0U, 0U);
        }

        return;
    }

    mano_message_script_add_t message;
    memset(&message, 0, sizeof(message));
    mano_net_field_copy(message.name, sizeof(message.name), name, name_size);

    (void)mano_session_client_send(session, MANO_MSG_SCRIPT_ADD, &message,
                                   sizeof(message));
}

void mano_session_scripts_submit_remove(mano_session_t *session,
                                        const char *name, size_t name_size) {
    if (!mano_session_scripts_can_admin(session) || name == NULL ||
        name_size == 0U || name_size >= MANO_NET_NAME_CAPACITY) {
        return;
    }

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx->host) {
        if (ctx->server != NULL) {
            (void)mano_script_host_remove((mano_server_state_t *)ctx->server,
                                          name, name_size);
        }

        return;
    }

    mano_message_script_remove_t message;
    memset(&message, 0, sizeof(message));
    mano_net_field_copy(message.name, sizeof(message.name), name, name_size);

    (void)mano_session_client_send(session, MANO_MSG_SCRIPT_REMOVE, &message,
                                   sizeof(message));
}

void mano_session_scripts_submit_play(mano_session_t *session, const char *name,
                                      size_t name_size, bool has_teleport_scene,
                                      int32_t teleport_scene) {
    if (!mano_session_scripts_can_admin(session) || name == NULL ||
        name_size == 0U || name_size >= MANO_NET_NAME_CAPACITY) {
        return;
    }

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx->host) {
        if (ctx->server != NULL) {
            (void)mano_script_host_start((mano_server_state_t *)ctx->server,
                                         name, name_size);
        }

        return;
    }

    mano_message_script_play_t message;
    memset(&message, 0, sizeof(message));
    mano_net_field_copy(message.name, sizeof(message.name), name, name_size);
    message.has_teleport = has_teleport_scene ? 1U : 0U;
    message.teleport_scene = teleport_scene;

    (void)mano_session_client_send(session, MANO_MSG_SCRIPT_PLAY, &message,
                                   sizeof(message));
}

void mano_session_scripts_submit_stop(mano_session_t *session) {
    if (!mano_session_scripts_can_admin(session)) {
        return;
    }

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx->host) {
        if (ctx->server != NULL) {
            mano_script_host_stop((mano_server_state_t *)ctx->server);
        }

        return;
    }

    mano_message_script_stop_t message = {.unused = 0U};

    (void)mano_session_client_send(session, MANO_MSG_SCRIPT_STOP, &message,
                                   sizeof(message));
}

void mano_session_scripts_pump(mano_session_t *session) {
    if (session == NULL) {
        return;
    }

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx == NULL) {
        return;
    }

    for (size_t index = 0U; index < ctx->pending_script_uploads.count;
         ++index) {
        mano_pending_script_upload_t *row =
            &ctx->pending_script_uploads.items[index];

        if (!row->active || row->offered || row->rel == NULL) {
            continue;
        }

        (void)mano_session_pump_upload_request(session);
        row->offered = true;
    }
}

void mano_session_scripts_update(mano_session_t *session) {
    if (session == NULL) {
        return;
    }

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx == NULL) {
        return;
    }

    for (size_t index = 0U; index < ctx->room_scripts_count; ++index) {
        if (ctx->room_scripts[index].name[0] == '\0') {
            continue;
        }

        // Readiness comes from the room's script list; feedback keys are
        // consumed by the play-script window when its generation advances.
    }

    ctx->script_playing =
        ctx->script_playing_name != NULL && ctx->script_playing_name[0] != '\0';
}
