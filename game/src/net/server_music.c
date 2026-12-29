#include <string.h>

#include "manotete/game/net/net_util.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/server_packet_io.h"
#include "manotete/game/net/server_state_accessors.h"
#include "manotete/game/net/server_voice.h"

void mano_server_music_publish(mano_server_state_t *state) {
    if (state == NULL) {
        return;
    }

    mano_server_data_t *data = mano_server_state_data(state);
    mano_message_global_music_t message;
    memset(&message, 0, sizeof(message));
    message.index = data->global_music_index;
    message.reserved = 0U;

    (void)mano_server_state_send(state, 0U, MANO_MSG_GLOBAL_MUSIC, &message,
                                 sizeof(message), true);
}

void mano_server_music_start(mano_server_state_t *state) {
    if (state == NULL) {
        return;
    }

    mano_server_data_t *data = mano_server_state_data(state);
    data->global_music_index = 0U;
    data->last_refresh = mano_net_ticks();
    mano_server_music_publish(state);
}

void mano_server_music_update(mano_server_state_t *state) {
    if (state == NULL) {
        return;
    }

    mano_server_data_t *data = mano_server_state_data(state);

    if (data->music_count == 0U || data->room == NULL || !data->room_open) {
        return;
    }

    if (data->last_refresh == 0ULL) {
        data->last_refresh = mano_net_ticks();
        return;
    }

    const uint64_t now = mano_net_ticks();

    /* Advance the global playlist every 30 seconds; the host owns the timing
       so every client plays the same track at the same ordinal. */
    if (now - data->last_refresh < 30000ULL) {
        return;
    }

    data->last_refresh = now;

    data->global_music_index =
        (data->global_music_index + 1U) % (uint32_t)data->music_count;

    mano_server_music_publish(state);
}

void mano_server_music_playlist(const mano_server_data_t *data, uint32_t *out,
                                size_t capacity, size_t *out_count) {
    if (out_count != NULL) {
        *out_count = 0U;
    }

    if (data == NULL || out == NULL || out_count == NULL) {
        return;
    }

    const size_t count =
        data->music_count < capacity ? data->music_count : capacity;

    for (size_t index = 0U; index < count; ++index) {
        out[index] = data->global_music_index;
    }

    *out_count = count;
}
