#include "manotete/game/net/server_scripts.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/server_limits.h"
#include "manotete/game/net/server_ops.h"
#include "manotete/game/net/server_packet_io.h"
#include "manotete/game/net/server_state_accessors.h"
#include "manotete/game/net/wire_writer.h"

mano_server_script_t *mano_server_find_script(mano_server_state_t *state,
                                              const char *name,
                                              size_t name_size) {
    if (state == NULL || name == NULL) {
        return NULL;
    }

    mano_server_data_t *data = mano_server_state_data(state);

    for (size_t index = 0U; index < data->script_rows.count; ++index) {
        mano_server_script_t *script = &data->script_rows.items[index];

        if (script->name != NULL &&
            mano_net_text_equal(script->name, strlen(script->name), name,
                                name_size)) {
            return script;
        }
    }

    return NULL;
}

mano_server_script_t *
mano_server_find_script_generation(mano_server_state_t *state,
                                   uint32_t generation) {
    if (state == NULL || generation == 0U) {
        return NULL;
    }

    mano_server_data_t *data = mano_server_state_data(state);

    for (size_t index = 0U; index < data->script_rows.count; ++index) {
        if (data->script_rows.items[index].generation == generation) {
            return &data->script_rows.items[index];
        }
    }

    return NULL;
}

mano_status_t mano_server_script_add(mano_server_state_t *state,
                                     const char *name, size_t name_size) {
    if (state == NULL || name == NULL || name_size == 0U ||
        name_size >= MANO_NET_NAME_CAPACITY) {
        return MANO_ERR_ALLOC;
    }

    if (mano_server_find_script(state, name, name_size) != NULL) {
        return MANO_ERR_ALLOC;
    }

    if (mano_script_host_add(state, name, name_size, NULL, 0U, 0U, 0U) ==
        MANO_OK) {
        return MANO_OK;
    }

    return MANO_ERR_ALLOC;
}

mano_status_t mano_server_script_remove(mano_server_state_t *state,
                                        const char *name, size_t name_size) {
    return mano_script_host_remove(state, name, name_size);
}

bool mano_server_script_ready(const mano_server_state_t *state,
                              const mano_server_script_t *script) {
    if (state == NULL || script == NULL || !script->published) {
        return false;
    }

    const mano_server_data_t *data =
        mano_server_state_data((mano_server_state_t *)state);

    for (size_t index = 0U; index < data->peers.count; ++index) {
        const mano_server_peer_t *peer = &data->peers.items[index];

        if (peer->joined && peer->entered && !peer->manifest_done) {
            return false;
        }
    }

    return true;
}

bool mano_server_scripts_ready(const mano_server_state_t *state) {
    if (state == NULL) {
        return false;
    }

    const mano_server_data_t *data =
        mano_server_state_data((mano_server_state_t *)state);

    for (size_t index = 0U; index < data->script_rows.count; ++index) {
        if (!mano_server_script_ready(state, &data->script_rows.items[index])) {
            return false;
        }
    }

    return true;
}

void mano_server_script_list_send(mano_server_state_t *state,
                                  uint32_t peer_id) {
    if (state == NULL) {
        return;
    }

    const mano_server_data_t *data = mano_server_state_data(state);

    const size_t count = data->script_rows.count < MANO_MAX_SCRIPTS
                             ? data->script_rows.count
                             : MANO_MAX_SCRIPTS;

    mano_message_script_list_t message;
    memset(&message, 0, sizeof(message));
    message.count = (uint32_t)count;

    for (size_t index = 0U; index < count; ++index) {
        const mano_server_script_t *script = &data->script_rows.items[index];
        mano_message_script_entry_t *entry = &message.scripts[index];

        if (script->name != NULL) {
            memcpy(entry->name, script->name,
                   mano_text_length(script->name, sizeof(entry->name) - 1U));
        }

        entry->scenes = script->scenes;
        entry->lines = script->lines;
    }

    (void)mano_server_state_send(state, peer_id, MANO_MSG_SCRIPT_LIST, &message,
                                 sizeof(message), true);
}

void mano_server_script_result(mano_server_state_t *state, uint32_t peer_id,
                               uint8_t action, uint8_t reason, const char *name,
                               size_t name_size) {
    if (state == NULL) {
        return;
    }

    const mano_server_peer_t *peer =
        mano_server_peer_by_id(mano_server_state_data(state), peer_id);

    if (peer == NULL || peer->net_peer == NULL) {
        return;
    }

    mano_message_script_result_t message;
    memset(&message, 0, sizeof(message));
    message.action = action;
    message.reason = reason;

    mano_wire_writer_t *writer =
        mano_wire_writer_create(message.name, sizeof(message.name));

    if (writer != NULL) {
        mano_wire_writer_copy(writer, name, name_size);
        mano_wire_writer_destroy(writer);
    }

    (void)mano_server_packet_enqueue(peer->net_peer, MANO_MSG_SCRIPT_RESULT,
                                     &message, sizeof(message), true);
}

void mano_server_script_update(mano_server_state_t *state) {
    if (state == NULL) {
        return;
    }

    /* Snapshot jobs are completed synchronously by mano_run_snapshot_job;
       advance the catalog sequence here when a script became publishable. */
    mano_server_data_t *data = mano_server_state_data(state);

    for (size_t index = 0U; index < data->script_rows.count; ++index) {
        mano_server_script_t *script = &data->script_rows.items[index];

        if (script->preparing && script->published) {
            script->preparing = false;
            ++data->script_list_seq;
        }
    }
}
