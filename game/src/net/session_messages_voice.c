#include "manotete/game/net/session_messages_voice.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/text.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/script_host_types.h"
#include "manotete/game/net/session.h"
#include "manotete/game/net/session_context.h"
#include "manotete/game/net/session_room.h"
#include "manotete/game/net/session_voice.h"
#include "manotete/game/play/room.h"

#define MANO_VOICE_RATE_FLOOR 3000U
#define MANO_VOICE_RATE_CEILING 192000U

void mano_session_apply_voice_chunk(mano_session_t *session, const void *data,
                                    size_t size) {
    if (session == NULL || data == NULL ||
        size < sizeof(mano_message_voice_t)) {
        return;
    }

    const mano_message_voice_t message = *(const mano_message_voice_t *)data;
    const bool last = (message.flags & MANO_VOICE_FLAG_LAST) != 0U;
    const size_t available = size - sizeof(message);

    const size_t frame_count =
        message.frame_count <= available / sizeof(int16_t)
            ? message.frame_count
            : available / sizeof(int16_t);

    if (frame_count == 0U && !last) {
        return;
    }

    if (frame_count > 0U && (message.sample_rate < MANO_VOICE_RATE_FLOOR ||
                             message.sample_rate > MANO_VOICE_RATE_CEILING)) {
        return;
    }

    const mano_session_context_t *ctx =
        (const mano_session_context_t *)mano_session_context(session);

    if (ctx == NULL || ctx->room == NULL) {
        return;
    }

    if ((message.speaker == 0U &&
         message.utterance < MANO_SCRIPT_UTTERANCE_BASE) ||
        message.scene < 0 ||
        (size_t)message.scene >= ctx->room->map.scenes.count) {
        return;
    }

    const int16_t *samples =
        frame_count > 0U
            ? (const int16_t *)((const uint8_t *)data + sizeof(message))
            : NULL;

    if (message.utterance != 0U && samples != NULL) {
        mano_session_voice_retain(session, message.utterance,
                                  (int)message.sample_rate, samples,
                                  frame_count, last);
    }
}

void mano_session_apply_voice_status(mano_session_t *session, const void *data,
                                     size_t size) {
    (void)size;

    if (session == NULL || data == NULL) {
        return;
    }

    const mano_message_voice_status_t *message =
        (const mano_message_voice_status_t *)data;

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx == NULL || ctx->room == NULL) {
        return;
    }

    const bool script_note = ctx->room->script.active && message->speaker == 0U;

    if (!script_note &&
        (message->speaker == 0U || message->scene < 0 ||
         (size_t)message->scene >= ctx->room->map.scenes.count)) {
        return;
    }

    ctx->room->voice_status.speaker = message->speaker;
    ctx->room->voice_status.has_scene = message->scene >= 0;
    ctx->room->voice_status.scene = message->scene;
    ctx->room->voice_status.phase = (mano_voice_status_phase_t)message->phase;
}

void mano_session_apply_chat_voice(mano_session_t *session, const void *data,
                                   size_t size) {
    (void)size;

    if (session == NULL || data == NULL) {
        return;
    }

    const mano_message_chat_t *chat = (const mano_message_chat_t *)data;
    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx == NULL || ctx->room == NULL) {
        return;
    }

    char text[MANO_NET_CHAT_CAPACITY];
    memcpy(text, chat->text, sizeof(text));

    (void)mano_session_room_repair_text(session, chat->speaker, text,
                                        sizeof(text));

    (void)mano_play_room_handle_chat(ctx->room, chat->speaker, text,
                                     mano_text_length(text, sizeof(text) - 1U),
                                     chat->utterance,
                                     chat->preset_voiced != 0U);
}

void mano_session_apply_chat_rejected(mano_session_t *session, const void *data,
                                      size_t size) {
    (void)size;

    if (session == NULL || data == NULL) {
        return;
    }

    const mano_message_chat_rejected_t *rejected =
        (const mano_message_chat_rejected_t *)data;

    mano_session_room_chat_rejected(session, rejected->reason);
}
