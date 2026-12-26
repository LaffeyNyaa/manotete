#ifndef MANOTETE_GAME_RECORDING_EVENT_H
#define MANOTETE_GAME_RECORDING_EVENT_H

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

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
    ScriptState,
    ScriptLine,
    Item,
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

struct voice_status_event {
    std::uint32_t speaker = 0;
    std::optional<std::int32_t> scene;
    std::uint32_t phase = 0;
};

/// The host-published global playlist ordinal at this point in the session.
struct music_event {
    std::uint32_t index = net::no_music_index;
};

/// One staged actor of a recorded script line. `sprite` is the room-relative
/// name the server published; the package holds the same file under `assets/`,
/// so a replay resolves it against the recording instead of a live catalog.
struct script_actor_event {
    std::string sprite;
    std::uint32_t position = 1;
    bool humanoid = true;
};

/// Starts or ends a script playback, as the server announced it. A journal
/// predating script events simply carries neither, and its replay never shows
/// a cinematic.
struct script_state_event {
    bool active = false;
    std::string name;
    std::uint32_t total_lines = 0;
};

/// One staged script line. The background and sprite paths are the
/// room-relative names the wire carried, and `echo` is the script's stored
/// indoor-echo snapshot, which only the server could resolve and a replay must
/// not re-derive from the listener's scene.
struct script_line_event {
    std::uint32_t line = 0;
    std::uint32_t total_lines = 0;
    std::uint32_t utterance = 0;
    bool voiced = false;
    bool preset_voiced = false;
    bool echo = false;
    std::string background;
    std::string name;
    std::array<std::uint8_t, 3> color{};
    std::string text;
    std::vector<script_actor_event> actors;
};

struct event {
    std::uint64_t time_ms = 0;
    event_kind kind = event_kind::Room;

    room_event room;
    chat_event chat;
    voice_event voice;
    voice_status_event status;
    music_event music;
    script_state_event script_state;
    script_line_event script_line;

    /// One authoritative item action outcome, kept in its wire layout so a
    /// replay renders the same system line and card the live room did; the
    /// event strings are display names, never localized text.
    net::message_item_event item;

    /// Decodes one journal line; false when the line is malformed.
    /// @param line One line of a recording journal.
    /// @param out Receives the decoded event on success.
    /// @return Whether the line was a well-formed event.
    /// @throws std::exception When JSON parsing or allocation fails.
    static bool decode(std::string_view line, event &out);
};

/// Encodes one event as a single JSON line ending with a newline.
std::string encode_event(const event &value);
} // namespace manotete::game::recording

#endif // MANOTETE_GAME_RECORDING_EVENT_H
