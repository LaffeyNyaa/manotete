#ifndef MANOTETE_GAME_RECORDING_REPLAY_STATE_H
#define MANOTETE_GAME_RECORDING_REPLAY_STATE_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "manotete/engine/media/audio.h"
#include "manotete/game/play/room.h"
#include "manotete/game/recording/event.h"

namespace manotete::game::recording {
/// Everything one replay derives from: the recorded map, its characters and the
/// journal, with every asset path already absolute. It is immutable after
/// loading so the playing thread and every worker derivation share it without
/// locking.
struct replay_source {
    std::string directory;

    /// The protocol version the manifest recorded; zero when the manifest could
    /// not be read, which makes the journal legacy.
    int protocol_version = 0;

    play::map map;
    std::vector<play::character> characters;
    std::vector<event> events;

    /// Voice event indices ordered by recorded start, so a journal line stamped
    /// when its encoding finished can never shift the audio off the timeline.
    /// The loading worker sorts it once instead of the playing thread.
    std::vector<std::size_t> voice_schedule;

    /// The recorded voice event of each utterance, built while the recording
    /// loads so a history button never scans the journal. It lives behind a
    /// pointer so moving a replay_source cannot throw: the debug STL map move
    /// allocates its sentinel and proxy, and the loading worker hands the
    /// source over through noexcept moves.
    std::unique_ptr<std::map<std::uint32_t, std::size_t>> utterance_events;

    /// Utterances whose recorded voice file exists, sorted: the history panel
    /// enables its play button only for these, and the check ran on the loading
    /// worker so the panel never touches the disk.
    std::vector<std::uint32_t> available_utterances;

    /// Content hashes of the item images the package really carries, checked on
    /// the loading worker: the play screen resolves only these, so a missing
    /// picture falls back to the card's placeholder without touching the disk
    /// on every frame. A vector keeps the implicit move constructor free of
    /// allocation, which a set's debug sentinel would break.
    std::vector<std::array<std::uint8_t, item::hash_size>>
        available_item_images;

    /// Playable length in milliseconds: the manifest value when it is known,
    /// otherwise the time of the last journal event.
    std::uint64_t duration_ms = 0;
};

/// Where a derivation stopped and which utterance the dialog reached.
struct replay_cursor {
    /// Index of the first journal event later than the derived time.
    std::size_t next_event = 0;

    /// Recording time of the last utterance that changed the dialog; zero while
    /// nothing was heard.
    std::uint64_t dialog_time_ms = 0;
};

/// Where one derivation reads the journal and how the room it builds numbers
/// its history. Both are plain counts, so a transposed pair would still compile
/// and would replay the wrong stretch under the wrong revisions.
struct replay_position {
    /// Recording time the derivation replays up to.
    std::uint64_t time_ms = 0;

    /// Revision the derived room's first history mutation takes; zero means
    /// nothing was carried over and the room seeds itself.
    std::uint64_t history_revision_seed = 0;
};

class replay_state {
  public:
    /// Reads the map, the character definitions and the journal of one
    /// recording directory. Returns false and a localized error when any of
    /// them is missing or malformed.
    static bool load_replay_source(const std::string &directory,
                                   replay_source &out, std::string &error);

    /// An older journal stored no utterance on a chat event, so each chat is
    /// paired with the same speaker's earliest unclaimed voice event that
    /// starts at or after it. Utterances the journal already carries are left
    /// alone.
    static void pair_legacy_voice_utterances(std::vector<event> &events);

    /// Attaches the recorded character data to every player that does not carry
    /// it yet, which is what makes names, colors and sprites show on a replay.
    static void
    attach_characters(play::room &target,
                      const std::vector<play::character> &characters);

    /// Applies one journal event to a room exactly as live playback does.
    /// Script lines resolve their recorded asset paths against `directory`, the
    /// recording being replayed.
    static void apply_event(play::room &target, const event &value,
                            const std::vector<play::character> &characters,
                            const std::string &directory,
                            replay_cursor &cursor);

    /// Replays every event at or before `time_ms`, continuing where `cursor`
    /// stopped so incremental playback and from-scratch derivations share one
    /// implementation.
    static void apply_events_up_to(play::room &target,
                                   const replay_source &source,
                                   std::uint64_t time_ms,
                                   replay_cursor &cursor);

    /// The room a recording shows at `position` with the given camera scene,
    /// music index included, so a room derived at the very start already
    /// carries what the host published. Stale notices are dropped because a
    /// jump must not replay them.
    static play::room derive_room(const replay_source &source,
                                  std::optional<int> camera_scene,
                                  bool voice_synthesis,
                                  const replay_position &position,
                                  replay_cursor &cursor);
};

/// The observer room every derivation starts from: map loaded, no player, the
/// spawn scene as the listener scene, and `history_revision_seed` as the
/// revision its first history mutation takes. A caller that rebuilds a room
/// passes the seed it carried from the room it last showed, so the history
/// panel never sees a cached revision twice; zero means nothing was carried
/// over and the room seeds itself.
play::room base_room(const replay_source &source,
                     std::uint64_t history_revision_seed);

/// The last music ordinal recorded at or before `time_ms`, used to seed a
/// derived room and to reconcile playback before a seek's worker result
/// arrives.
std::uint32_t music_index_at(const replay_source &source,
                             std::uint64_t time_ms);

/// Indices of the voice events spanning `time_ms`: started at or before it and
/// still running.
std::vector<std::size_t> voices_at(const std::vector<event> &events,
                                   std::uint64_t time_ms);

/// Where a seek asked to land, in seconds, together with the recording length
/// in milliseconds it is clamped to. One struct because seconds and
/// milliseconds are plain numbers that compile even swapped.
struct seek_target {
    double seconds = 0.0;
    std::uint64_t duration_ms = 0;
};

/// The journal time a seek lands on, clamped to the recording.
std::uint64_t seek_time_ms(const seek_target &target);

/// `clip` without everything before `from_ms`, so a seek into the middle of an
/// utterance starts it at the right sample.
engine::media::clip trim_voice(const engine::media::clip &clip,
                               std::uint64_t from_ms);
} // namespace manotete::game::recording

#endif // MANOTETE_GAME_RECORDING_REPLAY_STATE_H
