#ifndef MANOTETE_GAME_NET_PROTOCOL_CHAT_H
#define MANOTETE_GAME_NET_PROTOCOL_CHAT_H

#include <array>
#include <cstddef>
#include <cstdint>

#include "manotete/game/net/protocol_core.h"

namespace manotete::game::net {
struct message_chat {
    std::uint32_t speaker;

    /** The utterance the room queued for this text, or zero when it was never
        synthesized; clients use it to replay the voice from their own cache. */
    std::uint32_t utterance;

    std::array<char, chat_capacity> text;

    /** The expressive delivery the speaker picked; only the host reads it, as
        it alone synthesizes, and it applies the tone only on a speech model
        that accepts one. Zero is the default delivery. */
    std::uint8_t tone;

    /** The character preset the speaker sent, with one added so zero means an
        ordinary utterance; the host derives the text and voice from it. */
    std::uint8_t preset;

    /** Whether the preset carried its own recorded voice, which plays instead
        of synthesized speech and gets no AI-generated annotation. The host
        recomputes it from its own copy of the speaker's character. */
    std::uint8_t preset_voiced;

    std::array<std::uint8_t, 1> padding;
};

static_assert(sizeof(message_chat) == 524);

struct message_voice {
    std::uint32_t speaker;
    std::int32_t scene;
    std::uint32_t sample_rate;
    std::uint32_t frame_count;
    std::uint32_t utterance;
    std::uint32_t flags;
};

static_assert(sizeof(message_voice) == 24);

/** The chunk closes its utterance; no chunks follow it. */
inline constexpr std::uint32_t voice_flag_last = 1u;

struct message_voice_status {
    std::uint32_t speaker;
    std::int32_t scene;
    std::uint32_t phase;
    std::uint32_t padding;
};

static_assert(sizeof(message_voice_status) == 16);

/** Sent only to the speaker whose message the room refused. */
struct message_chat_rejected {
    std::uint32_t reason;
    std::uint32_t padding;
};

static_assert(sizeof(message_chat_rejected) == 8);

struct message_cooldown {
    std::int32_t scene;
    std::uint32_t remaining_ms;
};

static_assert(sizeof(message_cooldown) == 8);

/** One host-wide announcement; it plays in every scene without a speaker
    name, ignores the speech cooldown and then triggers the cooldown again. */
struct message_broadcast {
    std::array<char, chat_capacity> text;
};

static_assert(sizeof(message_broadcast) == chat_capacity);

/** How many retained lines a unique role hands to its next player. */
inline constexpr std::size_t history_restore_limit = 32;

/** One restored history line; the server sends a run of them behind a
    `message_history` count. `bot` marks a line a computer player spoke, so the
    history panel can annotate it without the stored text ever changing. */
struct message_history_line {
    std::array<char, name_capacity> name;
    std::array<char, chat_capacity> text;
    std::array<std::uint8_t, 3> color;
    std::uint8_t bot;

    /** Whether the room synthesized a voice for this utterance; a restored line
        carries no utterance id, so the history panel can only show a disabled
        button for it. */
    std::uint8_t voiced;

    /** Whether the voice came from a character preset, which carries no
        AI-generated annotation. */
    std::uint8_t preset_voiced;

    std::array<std::uint8_t, 2> padding;
};

static_assert(sizeof(message_history_line) == 584);

struct message_history {
    std::uint32_t count;
    std::uint32_t padding;
};

static_assert(sizeof(message_history) == 8);
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_PROTOCOL_CHAT_H
