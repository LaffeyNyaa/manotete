#ifndef MANOTETE_GAME_RECORDING_EVENT_H
#define MANOTETE_GAME_RECORDING_EVENT_H

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "manotete/game/net/protocol.h"

namespace manotete::game::recording {
/// The journal line carries this integer for an utterance whose scene is
/// unknown; in memory the event fields keep an empty optional instead, and
/// -1 stays the on-disk contract value of every journal written so far.
inline constexpr std::int32_t no_scene_journal_value = -1;

/// The kinds of event a recording journal carries, in wire order. `Unknown`
/// lets a newer format's events be skipped without rejecting the journal.
enum class event_kind : std::uint8_t {
    Room = 0,
    Chat,
    Voice,
    VoiceStatus,
    Music,
    Unknown,
};

/// One complete room snapshot, exactly as the server broadcast it.
struct room_event {
    net::message_room_state state{};
};

/// One utterance, timed at the moment its text appeared.
struct chat_event {
    std::uint32_t speaker = 0;
    std::optional<std::int32_t> scene;

    /// The voice utterance the room queued for this text, or zero when it was
    /// never synthesized; an older journal lacks the field entirely.
    std::uint32_t utterance = 0;

    /// Whether that voice came from a character preset, which carries no
    /// AI-generated annotation; an older journal lacks the field too.
    bool preset_voiced = false;

    std::string text;
};

/// One completed voice clip. It sounds over the recorded window
/// `[start_ms, start_ms + duration_ms)`, whose start is what playback schedules
/// by; the journal line itself may be stamped later, when encoding finished.
struct voice_event {
    std::uint32_t speaker = 0;
    std::optional<std::int32_t> scene;
    std::uint32_t utterance = 0;

    /// Milliseconds from the recording start to the first audible sample.
    std::uint64_t start_ms = 0;

    /// Audible length; the recorded window ends at the sum with `start_ms`.
    std::uint64_t duration_ms = 0;

    /// File path relative to the recording's voices directory.
    std::string file;
};

/// The voice work stage of one utterance.
struct voice_status_event {
    std::uint32_t speaker = 0;
    std::optional<std::int32_t> scene;
    std::uint32_t phase = 0;
};

/// The host-published global playlist ordinal at this point in the session.
struct music_event {
    std::uint32_t index = net::no_music_index;
};

/// One timestamped journal entry.
struct event {
    std::uint64_t time_ms = 0;
    event_kind kind = event_kind::Room;

    room_event room;
    chat_event chat;
    voice_event voice;
    voice_status_event status;
    music_event music;
};

/// Encodes one event as a single JSON line ending with a newline.
std::string encode_event(const event &value);

/// Decodes one journal line; false when the line is malformed.
bool decode_event(std::string_view line, event &out);
} // namespace manotete::game::recording

#endif // MANOTETE_GAME_RECORDING_EVENT_H
