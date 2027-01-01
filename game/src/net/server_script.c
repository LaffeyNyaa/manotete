#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/script_host.h"
#include "manotete/game/net/server_state.h"

mano_server_script_playback_t *
mano_script_host_playback(mano_server_state_t *state) {
    if (state == NULL || !mano_server_state_data(state)->playback_active) {
        return NULL;
    }

    return &mano_server_state_data(state)->playback;
}

void mano_script_host_stop(mano_server_state_t *state) {
    if (state == NULL) {
        return;
    }

    mano_server_data_t *data = mano_server_state_data(state);
    mano_server_script_playback_destroy(&data->playback);
    memset(&data->playback, 0, sizeof(data->playback));
    data->playback_active = false;
}

mano_status_t mano_script_host_start(mano_server_state_t *state,
                                     const char *name, size_t name_size) {
    if (state == NULL || name == NULL || name_size == 0U) {
        return MANO_ERR_INVALID;
    }

    mano_server_data_t *data = mano_server_state_data(state);

    if (data->script_rows.count == 0U) {
        return MANO_ERR_NOT_FOUND;
    }

    bool found = false;

    for (size_t index = 0U; index < data->script_rows.count; ++index) {
        if (mano_net_text_equal(
                data->script_rows.items[index].name,
                data->script_rows.items[index].name != NULL
                    ? strlen(data->script_rows.items[index].name)
                    : 0U,
                name, name_size)) {
            found = true;
            break;
        }
    }

    if (!found) {
        return MANO_ERR_NOT_FOUND;
    }

    mano_script_host_stop(state);
    data->playback.name = mano_net_str_dup(name, name_size);
    data->playback.next_line_ticks = 0ULL;
    data->playback.utterance = MANO_SCRIPT_UTTERANCE_BASE;
    data->playback_active = true;
    return MANO_OK;
}

mano_status_t mano_script_host_add(mano_server_state_t *state, const char *name,
                                   size_t name_size, const char *script_id,
                                   size_t id_size, uint32_t scenes,
                                   uint32_t lines) {
    if (state == NULL || name == NULL || name_size == 0U) {
        return MANO_ERR_INVALID;
    }

    mano_server_data_t *data = mano_server_state_data(state);

    if (data->script_rows.count >= MANO_MAX_SCRIPTS) {
        return MANO_ERR_RANGE;
    }

    for (size_t index = 0U; index < data->script_rows.count; ++index) {
        if (mano_net_text_equal(
                data->script_rows.items[index].name,
                data->script_rows.items[index].name != NULL
                    ? strlen(data->script_rows.items[index].name)
                    : 0U,
                name, name_size)) {
            return MANO_ERR_STATE;
        }
    }

    MANO_NET_LIST_PUSH(&data->script_rows, (mano_server_script_t){0});

    mano_server_script_t *script =
        &data->script_rows.items[data->script_rows.count - 1U];

    script->name = mano_net_str_dup(name, name_size);

    script->script_id =
        script_id != NULL ? mano_net_str_dup(script_id, id_size) : NULL;

    script->scenes = scenes;
    script->lines = lines;
    script->generation = ++data->script_generation;
    script->published = true;
    ++data->script_list_seq;
    return MANO_OK;
}

mano_status_t mano_script_host_remove(mano_server_state_t *state,
                                      const char *name, size_t name_size) {
    if (state == NULL || name == NULL) {
        return MANO_ERR_INVALID;
    }

    mano_server_data_t *data = mano_server_state_data(state);

    for (size_t index = 0U; index < data->script_rows.count; ++index) {
        mano_server_script_t *script = &data->script_rows.items[index];

        if (mano_net_text_equal(
                script->name, script->name != NULL ? strlen(script->name) : 0U,
                name, name_size)) {
            if (data->playback_active && data->playback.name != NULL &&
                strcmp(data->playback.name, script->name) == 0) {
                mano_script_host_stop(state);
            }

            mano_server_script_destroy(script);
            MANO_NET_LIST_REMOVE_AT(&data->script_rows, index);
            ++data->script_list_seq;
            return MANO_OK;
        }
    }

    return MANO_ERR_INVALID;
}
