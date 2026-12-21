#ifndef MANOTETE_GAME_NET_PROTOCOL_SCRIPT_H
#define MANOTETE_GAME_NET_PROTOCOL_SCRIPT_H

#include <array>
#include <cstdint>

#include "manotete/game/net/protocol_core.h"

namespace manotete::game::net {
/// One actor the host staged for the running script line: the sprite file it
/// resolved from the host's own libraries, the position (0 center, 1 left, 2
/// right) and whether that sprite is a humanoid bust, which the host takes from
/// the staged expression's own framing. The client maps `sprite` to the file
/// its content cache already holds, so staging a line never needs the script or
/// its bound map on the client.
struct message_script_actor {
    std::array<char, rel_capacity> sprite{};
    std::uint32_t position = 0;
    std::uint8_t humanoid = 0;
    std::array<std::uint8_t, 3> padding{};
};

static_assert(sizeof(message_script_actor) == 520);

/// Starts or ends a script playback on every client, and repeats the running
/// state to a late joiner so it hides its controls and joins the story at
/// once. `name` is the playing script's display name.
struct message_script_state {
    std::uint8_t active = 0;
    std::array<std::uint8_t, 3> padding{};
    std::uint32_t total_lines = 0;
    std::array<char, name_capacity> name{};
};

static_assert(sizeof(message_script_state) == 72);

/// One staged line: everything a client draws without reading the script or its
/// bound map, because the host resolved the background and sprite files and the
/// voice. `utterance` is the room voice queued for the line, zero when it has
/// none. `scene` and `music` are reserved and stay zero: the line's audio is
/// placed by the voice chunks, which every listener re-scenes to its own
/// position, and its music switches ride the GlobalMusic broadcast. `echo`
/// says whether the line's voice carries the indoor echo of the map scene the
/// script entry binds, which only the server can resolve.
struct message_script_line {
    std::uint32_t line = 0;
    std::uint32_t total_lines = 0;
    std::uint32_t utterance = 0;
    std::uint32_t music = 0;
    std::uint32_t actor_count = 0;
    std::int32_t scene = 0;
    std::uint8_t voiced = 0;
    std::uint8_t preset_voiced = 0;
    std::uint8_t echo = 0;
    std::array<std::uint8_t, 1> padding{};
    std::array<char, rel_capacity> background{};
    std::array<char, chat_capacity> text{};
    std::array<char, name_capacity> name{};
    std::array<std::uint8_t, 3> color{};
    std::array<std::uint8_t, 1> padding2{};
    std::array<message_script_actor, max_script_actors> actors{};
};

static_assert(sizeof(message_script_line) == 2680);

/// How many room scripts one room may hold at once, so admin uploads cannot
/// grow a serving room without a bound.
inline constexpr std::size_t max_room_scripts = 32;

/// The admin actions a script result can answer, so a client can tell which
/// pending request a reason belongs to.
enum class script_action : std::uint8_t {
    Add = 0,
    Remove,
    Play,
    Stop,
};

/// Why the room refused one admin script action; the client maps each value
/// to its own localized message.
enum class script_error : std::uint8_t {
    None = 0,
    NotAdmin,
    DuplicateName,
    Capacity,
    InvalidName,
    InvalidSnapshot,
    SnapshotMissing,
    SnapshotInvalid,
    SnapshotTooLarge,
    NotReady,
    AlreadyPlaying,
    NotFound,
    StorageFailed,
    UploadFailed,
};

/// One admin's request to add a script it has already packed as a room
/// snapshot and offered under `snapshot`.
struct message_script_add {
    std::array<char, name_capacity> name{};
    std::array<char, rel_capacity> snapshot{};
};

static_assert(sizeof(message_script_add) == 576);

/// Removes one script from the room without touching any admin's library.
struct message_script_remove {
    std::array<char, name_capacity> name{};
};

static_assert(sizeof(message_script_remove) == 64);

/// Plays one room script for everybody; `has_teleport` distinguishes the
/// optional room scene index from its zero value.
struct message_script_play {
    std::array<char, name_capacity> name{};
    std::int32_t teleport_scene = 0;
    std::uint8_t has_teleport = 0;
    std::array<std::uint8_t, 3> padding{};
};

static_assert(sizeof(message_script_play) == 72);

/// Ends the running playback without moving anybody; one byte keeps the
/// payload non-empty like every other wire message.
struct message_script_stop {
    std::uint8_t unused = 0;
};

static_assert(sizeof(message_script_stop) == 1);

/// One room script as the admin window lists it: `uploading` marks an entry
/// whose assets are still being prepared, `published` that all of its assets
/// are catalogued and `synced` that every player already downloaded them.
struct message_script_entry {
    std::array<char, name_capacity> name{};
    std::uint32_t scenes = 0;
    std::uint32_t lines = 0;
    std::uint8_t uploading = 0;
    std::uint8_t published = 0;
    std::uint8_t synced = 0;
    std::array<std::uint8_t, 1> padding{};
};

static_assert(sizeof(message_script_entry) == 76);

/// The whole room script list at once, so every admin window and every late
/// joiner rebuilds its rows from one snapshot instead of diffing singles.
struct message_script_list {
    std::uint32_t count = 0;
    std::uint32_t padding = 0;
    std::array<message_script_entry, max_room_scripts> scripts{};
};

static_assert(sizeof(message_script_list) == 2440);

/// Whether one admin script action succeeded and why not when it did not;
/// sent only to the admin that asked, with the affected script's name.
struct message_script_result {
    std::uint8_t ok = 0;
    std::uint8_t action = 0;
    std::uint8_t reason = 0;
    std::uint8_t padding = 0;
    std::array<char, name_capacity> name{};
};

static_assert(sizeof(message_script_result) == 68);
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_PROTOCOL_SCRIPT_H
