#ifndef MANOTETE_GAME_NET_SCRIPT_HOST_H
#define MANOTETE_GAME_NET_SCRIPT_HOST_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/game/data/tone.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/play/room.h"

namespace manotete::game::data {
class store;
} // namespace manotete::game::data

namespace manotete::game::net {
struct server_state;

/// The first utterance id a script voice takes; the range stays clear of both
/// the synthesized and the preset ranges so the room never reuses an id.
inline constexpr std::uint32_t script_utterance_base = 0xC0000000U;

/// One character a running script stage shows, resolved on the host so a client
/// needs neither the script nor its bound map to draw it.
struct server_script_actor {
    std::string sprite;
    std::uint32_t position = 1;
    bool humanoid = true;
};

/// One line of the running script, flattened from the host's script library:
/// the background and cast files, the recorded voice file and the room playlist
/// slot to switch to. Only the lines a running playback actually needs stay
/// resident; the document itself is the library's own copy, so nothing here
/// duplicates it.
struct server_script_line {
    std::string background;
    std::string name;
    std::array<std::uint8_t, 3> color{};
    std::string text;

    /// The text the line's voice was synthesized from, which a translated line
    /// keeps apart from the text the dialogue box shows; empty means `text`.
    std::string speech;

    std::string voice;
    std::uint32_t music = no_music_index;
    std::vector<server_script_actor> actors;

    /// The speaking character as the room runtime wants it, held once per
    /// distinct character in `server_script_playback::speakers`, so a long
    /// script does not copy a whole glossary into every line; an unnamed line
    /// keeps `has_speaker` false and the index meaningless.
    std::uint32_t speaker = 0;

    bool has_speaker = false;

    /// Whether the line's voice carries the indoor echo of the map scene the
    /// script entry binds; the host resolves it so a client needs neither the
    /// script nor its bound map.
    bool echo = false;

    data::tts_tone tone = data::tts_tone::Default;
};

/// The playback the room runs: the flattened lines, the line the room is on and
/// the tick the next line may start.
struct server_script_playback {
    bool active = false;
    std::string name;
    std::vector<server_script_line> lines;

    /// The resolved speaking characters the lines index into, so the synthesis
    /// pipeline reads one copy of each character's settings.
    std::vector<play::character> speakers;

    std::size_t line = 0;
    std::uint64_t next_line_ticks = 0;
    std::uint32_t utterance = 0;
    std::uint32_t voice_speaker = 0;
    std::uint32_t voice_scene = 0;
    std::uint32_t music = no_music_index;

    /// The room's playlist position the playback took over, so the room's own
    /// music comes back on the track it was on once the playback ends.
    std::uint32_t resume_music = no_music_index;

    std::optional<std::int32_t> teleport_scene;
};

/// One script the room holds. A host-library script is read from the host's
/// own store; an admin's uploaded snapshot brings its own extracted store and
/// catalog prefix, so the room keeps only the identity, the counts and how far
/// the publishing of its asset files has come.
struct server_script {
    std::string name;
    std::uint32_t scenes = 0;
    std::uint32_t lines = 0;
    std::uint32_t pending = 0;
    bool published = false;

    /// Which add produced this entry; a publish batch the entry does not match
    /// any more is the leftover of a removed script and registers nowhere.
    std::uint32_t generation = 0;

    /// The snapshot archive the admin offered for this entry, empty for a
    /// script the host added from its own library.
    std::string snapshot_rel;

    /// The peer whose upload supplies `snapshot_rel`; zero for a host script.
    std::uint32_t uploader = 0;

    /// The script document's id inside the source store.
    std::string script_id;

    /// The catalog path every file of this entry is registered under; empty
    /// for a host script, whose files keep their library paths.
    std::string rel_prefix;

    /// The extracted snapshot library, kept alive until the room closes even
    /// after the entry is removed; null for a host-library script.
    std::shared_ptr<data::store> store;

    /// The room's catalog sequence when this entry's files were registered: a
    /// peer must report a later CatalogState before its missing count says
    /// anything about this script.
    std::uint32_t publish_seq = 0;

    /// When the add was accepted or its snapshot upload last advanced, so a
    /// snapshot whose upload never finishes can time out.
    std::uint64_t snapshot_ticks = 0;

    /// Whether a snapshot worker is already reading this entry's archive.
    bool preparing = false;

    /// Whether the entry came from an admin's uploaded snapshot instead of the
    /// host's own library.
    bool uploaded = false;
};

/// One file of one script a worker hashes; a batch groups the files of one
/// script so the registering pass keeps the publish order.
struct script_publish_file {
    resource_kind kind = resource_kind::ScriptJson;
    std::string rel;
    std::string path;
    std::uint32_t size = 0;
    std::array<std::uint8_t, hash_size> digest{};
    bool ok = false;
};

/// The files of one script hashed as one worker job; `generation` pins the
/// batch to the add that queued it, so a stale batch of a removed and re-added
/// script never registers into the new entry.
struct script_publish_batch {
    std::string name;
    std::uint32_t generation = 0;
    std::vector<script_publish_file> files;
};

/// One admin snapshot waiting on a worker: the add ticket it belongs to, the
/// cached archive the upload left behind and the fresh root it extracts to.
struct script_snapshot_job {
    std::string name;
    std::uint32_t generation = 0;
    std::uint32_t uploader = 0;
    std::string archive_path;
    std::string root;
};

/// What one snapshot worker produced: the add it answers, the reason it failed
/// (None on success) and, on success, the extracted library and the files the
/// room must catalog for it.
struct script_snapshot_result {
    std::string name;
    std::uint32_t generation = 0;
    std::uint32_t uploader = 0;
    script_error reason = script_error::None;
    std::shared_ptr<data::store> store;
    std::string script_id;
    std::uint32_t scenes = 0;
    std::uint32_t lines = 0;
    std::vector<script_publish_file> files;
};

namespace server_detail {
/// Adds one host-library script to the room and publishes every asset it
/// references on a worker; false when the library has no such script, the
/// script carries no line, or it is already added.
bool script_add(server_state &state, std::string_view name);

/// Removes one script the room holds; the catalog entries it published stay,
/// because a peer may still be transferring one of them, so a removal only
/// promises that the room no longer plays the script. A running playback of it
/// stops first.
void script_remove(server_state &state, std::string_view name);

/// Registers the files the publish workers hashed, in batch order.
void collect_script_publishes(server_state &state);

/// Reads one admin snapshot archive on a worker, extracts it below the job's
/// fresh root and derives every file the room has to catalog.
script_snapshot_result run_snapshot_job(const script_snapshot_job &job);

/// Whether one room script published all its assets, the host still holds
/// them, and every joined player already reported a catalog state past them.
bool script_ready(const server_state &state, const server_script &script);

/// Whether every added script published all its assets and every player in the
/// room already downloaded them.
bool scripts_ready(const server_state &state);

/// Starts playing one added script for the whole room; false while the room is
/// not ready, the script is not one the room added, or it is still
/// publishing.
bool script_play(server_state &state, std::string_view name,
                 std::optional<std::int32_t> teleport_scene);

/// Ends a running playback; `teleport` decides whether everybody moves to the
/// configured scene, so an admin's Stop leaves them where they are.
void script_stop(server_state &state, bool teleport);

/// Advances the running playback: stages the next line and, once the room's
/// voice for the current line drained, waits the line gap and moves on.
void update_script_playback(server_state &state);

/// Sends one peer the playback state and the current line, so a late joiner
/// joins the running script at once.
void script_send_state(server_state &state, std::uint32_t peer);
} // namespace server_detail
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_SCRIPT_HOST_H
