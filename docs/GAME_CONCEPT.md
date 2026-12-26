# Game concept

- `Manotete` is a multiplayer online visual novel. The visuals are 2D, but every scene maps to a 3D coordinate; each player has a listener in that space for audio, and entering a scene snaps the listener's position and angle to that scene's.
- An observer is a player without a character: it has a listener like everyone else, occupies a room slot, and can only perceive what reaches that listener. Other players cannot perceive observers.
- A player joins a room by entering character selection, one list decides who is in it and holds every member's slot, and the protocol and game versions must both match; admission, joining and player-list rules live in [LOBBY.md](LOBBY.md).
- Characters, maps and scripts are stored under their display name: the name is the id and the folder name, so renaming cascades to folders, files, references and remote identities; legacy folders migrate automatically on launch.
- A script embeds a snapshot of its cast and bound map: editing and playback resolve it snapshot-first with the library as fallback, saving merges the library in but never drops entries the library lost, and a script package imports into the script's own folder only, never the library. See [SCREENS.md](SCREENS.md) and [PLAY_SCRIPT.md](PLAY_SCRIPT.md).
- Downloaded resources live only in the machine's content-addressed cache under `<user data>/cache/resource_store`, never in its `characters` or `maps` library folders. Items are admin-created and held only in the server's memory; item actions are server-authoritative, outcomes are speakerless room system lines, and the backpack shows only the local character's share. See [ITEMS.md](ITEMS.md).

## Recording

- Every game entry is recorded automatically. A recording is self-contained and keeps the whole room, not only what the recording client could perceive, so it can be replayed from any observer position and handed to other players. See [RECORDING.md](RECORDING.md).
- The main menu can play a recording as its background, using the same playback data and audio attenuation as a replay. Recording media, the journal, package I/O, playback loading and seeking run on worker threads; recordings under three minutes are pruned on launch and on returning to the menu before the menu becomes visible, never while in use or still finalizing. Several instances may share one recordings folder: an activity lock marks what another instance is writing or reading, a blocked deletion moves the directory to a trash instead of half-removing it, and a new directory name is claimed atomically.
- The play screen draws from one shared room model fed either by the live network session or by recording playback, so new room state and play rules belong in that shared model rather than in the session. The play screen reaches its source only through `play::driver`; a capability added there must be forwarded by the network adapter as well as implemented by the session.

## Music

- The host chooses the global music track by playlist index and sends only the index, never a playback position; clients follow it, and replay keeps the track running across a seek when the recorded index is unchanged. A scene's own music still takes priority while it plays. Room ownership and playlist rules live in [LOBBY.md](LOBBY.md).
- Music is decoded on a background thread into a bounded ring buffer; the mix callback only applies the shared source gain and clamped Music volume and linearly resamples from it, matching preview and export without startup gain smoothing, so starting or switching tracks never blocks a frame.

## Voice and space

- Voice is audible only within a short radius: it fades linearly with distance (`voice_max_distance` is `5` metres) and is silent at and beyond the limit, with no minimum floor, so players must be near the speaker to hear them.
- A voice never carries between floors, neither upward nor downward: a ceiling blocks speech completely. Positions sort into floors by their y at the scene floor spacing (`floor_height` is `3` metres), so an utterance between two floors is imperceptible everywhere — no audio, no dialog text, no history entry and no notice.
- A scene can enable `Indoor echo`; when the listener and the speaker are both in the same scene that enables it, the voice carries a clearly separated, decaying discrete echo (`~70` ms between repeats) with a short diffuse body, following voice volume and distance instead of the wall effect. The repeats start after the dry voice so the echo never masks it. A same-scene voice uses only one of the two effects.
- Voice heard from another scene always passes through a wall: it is muffled and carries a dark, decaying reverberation. When the speaker's own scene enables `Indoor echo`, the muffled voice also keeps that scene's discrete echo, so the reverb of the room it was spoken in survives the wall. This effect is always enabled and applies only to voice, never to music.
- Online speech synthesis and its provider details live in [INFERENCE.md](INFERENCE.md).

## Architecture

- `engine` holds base functionality, landing there first before the game calls it; `game` holds game-specific code. `engine::online` never exposes inference types, `engine::core` never depends on `engine::online`, and shared types belong in `core`.
- The engine never names a game concept: the settings schema lives in `game::core`, `engine::media::audio` runs the audible rule installed with `audio::set_rule`, and the scene, floor and carry-distance logic lives in the game's shared room model.
- `game/src/net` holds the host's server and the clients. A serving room stays within a small resident footprint: stream a resource from its cached file instead of buffering the whole file, bound each peer's outbound queue and the shared partial-upload buffers, and keep the five-minute `Server memory` log line meaningful; sync mechanics live in [SCREENS.md](SCREENS.md). The play-script window serves every logged-in admin by packing a script from their own library into a self-contained room snapshot whose files the host's server catalogs and resolves, while the server owns playback timing; see [PLAY_SCRIPT.md](PLAY_SCRIPT.md).
- `apps` holds per-platform entry points, including the desktop headless `--import` and `--map` modes ([COMMAND_LINE.md](COMMAND_LINE.md)); `inference` ships as a dynamic library loaded when both the library and model file are present ([INFERENCE.md](INFERENCE.md)); `third_party` holds upstream files verbatim and is never modified.
