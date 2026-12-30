#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/text.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/game/data/script.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/server_bots_speech.h"
#include "manotete/game/net/server_packet_io.h"
#include "manotete/game/net/server_scripts.h"
#include "manotete/game/net/server_state_accessors.h"
#include "manotete/game/net/server_voice.h"

#define MANO_SCRIPT_LINE_INTERVAL_MS 2200ULL

void mano_server_script_play(mano_server_state_t *state, uint32_t peer_id,
                             const char *name, size_t name_size,
                             bool has_teleport_scene, int32_t teleport_scene) {
    if (state == NULL || name == NULL) {
        return;
    }

    const mano_server_peer_t *peer =
        mano_server_peer_by_id(mano_server_state_data(state), peer_id);

    if (peer == NULL || !peer->admin) {
        mano_server_script_result(state, peer_id, MANO_SCRIPT_ACTION_PLAY,
                                  MANO_SCRIPT_ERROR_NOTADMIN, name, name_size);

        return;
    }

    if (mano_script_host_playback(state) != NULL) {
        mano_server_script_result(state, peer_id, MANO_SCRIPT_ACTION_PLAY,
                                  MANO_SCRIPT_ERROR_ALREADYPLAYING, name,
                                  name_size);

        return;
    }

    const mano_status_t status = mano_script_host_start(state, name, name_size);

    if (status != MANO_OK) {
        mano_server_script_result(state, peer_id, MANO_SCRIPT_ACTION_PLAY,
                                  MANO_SCRIPT_ERROR_NOTFOUND, name, name_size);

        return;
    }

    mano_server_data_t *data = mano_server_state_data(state);
    data->playback.has_teleport_scene = has_teleport_scene;
    data->playback.teleport_scene = teleport_scene;
    data->playback.next_line_ticks = mano_net_ticks();
    data->playback.music = MANO_NO_MUSIC_INDEX;
    data->playback.resume_music = data->global_music_index;

    const mano_message_script_state_t state_msg =
        mano_server_script_state_message(state);

    (void)mano_server_state_send(state, 0U, MANO_MSG_SCRIPT_STATE, &state_msg,
                                 sizeof(state_msg), true);

    mano_server_script_playback_update(state);
}

void mano_server_script_stop(mano_server_state_t *state) {
    if (state == NULL) {
        return;
    }

    const bool was_active = mano_script_host_playback(state) != NULL;
    mano_script_host_stop(state);

    if (was_active) {
        const mano_message_script_state_t state_msg =
            mano_server_script_state_message(state);

        (void)mano_server_state_send(state, 0U, MANO_MSG_SCRIPT_STATE,
                                     &state_msg, sizeof(state_msg), true);
    }
}

mano_message_script_state_t
mano_server_script_state_message(const mano_server_state_t *state) {
    mano_message_script_state_t message;
    memset(&message, 0, sizeof(message));

    if (state == NULL) {
        return message;
    }

    const mano_server_data_t *data =
        mano_server_state_data((mano_server_state_t *)state);

    if (!data->playback_active) {
        return message;
    }

    message.active = 1U;
    message.total_lines = (uint32_t)data->playback.lines.count;

    if (data->playback.name != NULL) {
        memcpy(
            message.name, data->playback.name,
            mano_text_length(data->playback.name, sizeof(message.name) - 1U));
    }

    return message;
}

bool mano_server_script_line_message(const mano_server_state_t *state,
                                     mano_message_script_line_t *out) {
    if (state == NULL || out == NULL) {
        return false;
    }

    const mano_server_data_t *data =
        mano_server_state_data((mano_server_state_t *)state);

    if (!data->playback_active ||
        data->playback.line >= data->playback.lines.count) {
        return false;
    }

    const mano_server_script_line_t *line =
        &data->playback.lines.items[data->playback.line];

    memset(out, 0, sizeof(*out));
    out->line = (uint32_t)data->playback.line;
    out->total_lines = (uint32_t)data->playback.lines.count;
    out->utterance = data->playback.utterance;
    out->music = line->music;

    out->scene =
        data->playback.has_teleport_scene ? data->playback.teleport_scene : -1;

    out->echo = line->echo ? 1U : 0U;
    out->voiced = line->voice != NULL ? 1U : 0U;
    memcpy(out->color, line->color, sizeof(out->color));

    if (line->background != NULL) {
        memcpy(
            out->background, line->background,
            mano_text_length(line->background, sizeof(out->background) - 1U));
    }

    if (line->text != NULL) {
        memcpy(out->text, line->text,
               mano_text_length(line->text, sizeof(out->text) - 1U));
    }

    if (line->name != NULL) {
        memcpy(out->name, line->name,
               mano_text_length(line->name, sizeof(out->name) - 1U));
    }

    const size_t actor_count = line->actors.count < MANO_MAX_SCRIPT_ACTORS
                                   ? line->actors.count
                                   : MANO_MAX_SCRIPT_ACTORS;

    out->actor_count = (uint32_t)actor_count;

    for (size_t index = 0U; index < actor_count; ++index) {
        const mano_server_script_actor_t *actor = &line->actors.items[index];
        out->actors[index].position = actor->position;
        out->actors[index].humanoid = actor->humanoid ? 1U : 0U;

        if (actor->sprite != NULL) {
            memcpy(out->actors[index].sprite, actor->sprite,
                   mano_text_length(actor->sprite,
                                    sizeof(out->actors[index].sprite) - 1U));
        }
    }

    return true;
}

void mano_server_script_playback_update(mano_server_state_t *state) {
    if (state == NULL || !mano_server_state_data(state)->playback_active) {
        return;
    }

    mano_server_data_t *data = mano_server_state_data(state);
    const uint64_t now = mano_net_ticks();

    if (data->playback.next_line_ticks != 0ULL &&
        now < data->playback.next_line_ticks) {
        return;
    }

    if (data->playback.line >= data->playback.lines.count) {
        mano_server_script_stop(state);
        return;
    }

    mano_message_script_line_t line;

    if (mano_server_script_line_message(state, &line)) {
        (void)mano_server_state_send(state, 0U, MANO_MSG_SCRIPT_LINE, &line,
                                     sizeof(line), true);

        const char *name = mano_wire_text(line.name, sizeof(line.name), NULL);
        const char *text = mano_wire_text(line.text, sizeof(line.text), NULL);

        mano_bot_hear_script_line(state, name, strlen(name), text,
                                  strlen(text));

        ++data->playback.utterance;
        ++data->playback.line;
    }

    data->playback.next_line_ticks = now + MANO_SCRIPT_LINE_INTERVAL_MS;
}
