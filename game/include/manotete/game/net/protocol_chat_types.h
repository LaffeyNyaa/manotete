#ifndef MANO_GAME_NET_PROTOCOL_CHAT_TYPES_H
#define MANO_GAME_NET_PROTOCOL_CHAT_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/game/net/protocol_core.h"

/// Fixed wire layout of `mano_message_chat_t`.
typedef struct mano_message_chat {
    uint32_t speaker;

    /// The utterance the room queued for this text, or zero when it was never
    /// synthesized; clients use it to replay the voice from their own cache.
    uint32_t utterance;

    char text[MANO_NET_CHAT_CAPACITY];

    /// The expressive delivery the speaker picked; only the host reads it, as
    /// it alone synthesizes, and it applies the tone only on a speech model
    /// that accepts one. Zero is the default delivery.
    uint8_t tone;

    /// The character preset the speaker sent, with one added so zero means an
    /// ordinary utterance; the host derives the text and voice from it.
    uint8_t preset;

    /// Whether the preset carried its own recorded voice, which plays instead
    /// of synthesized speech and gets no AI-generated annotation. The host
    /// recomputes it from its own copy of the speaker's character.
    uint8_t preset_voiced;

    uint8_t padding[1];
} mano_message_chat_t;

/// Fixed wire layout of `mano_message_voice_t`.
typedef struct mano_message_voice {
    uint32_t speaker;
    int32_t scene;
    uint32_t sample_rate;
    uint32_t frame_count;
    uint32_t utterance;
    uint32_t flags;
} mano_message_voice_t;

#define MANO_VOICE_FLAG_LAST 1U

/// Fixed wire layout of `mano_message_voice_status_t`.
typedef struct mano_message_voice_status {
    uint32_t speaker;
    int32_t scene;
    uint32_t phase;
    uint32_t padding;
} mano_message_voice_status_t;

/// Fixed wire layout of `mano_message_chat_rejected_t`.
typedef struct mano_message_chat_rejected {
    uint32_t reason;
    uint32_t padding;
} mano_message_chat_rejected_t;

/// Fixed wire layout of `mano_message_cooldown_t`.
typedef struct mano_message_cooldown {
    int32_t scene;
    uint32_t remaining_ms;
} mano_message_cooldown_t;

/// Fixed wire layout of `mano_message_broadcast_t`.
typedef struct mano_message_broadcast {
    char text[MANO_NET_CHAT_CAPACITY];
} mano_message_broadcast_t;

#define MANO_HISTORY_RESTORE_LIMIT 32

/// Fixed wire layout of `mano_message_history_line_t`.
typedef struct mano_message_history_line {
    char name[MANO_NET_NAME_CAPACITY];
    char text[MANO_NET_CHAT_CAPACITY];
    uint8_t color[3];
    uint8_t bot;

    /// Whether the room synthesized a voice for this utterance; a restored line
    /// carries no utterance id, so the history panel can only show a disabled
    /// button for it.
    uint8_t voiced;

    /// Whether the voice came from a character preset, which carries no
    /// AI-generated annotation.
    uint8_t preset_voiced;

    uint8_t padding[2];
} mano_message_history_line_t;

/// Fixed wire layout of `mano_message_history_t`.
typedef struct mano_message_history {
    uint32_t count;
    uint32_t padding;
} mano_message_history_t;

#endif // MANO_GAME_NET_PROTOCOL_CHAT_TYPES_H
