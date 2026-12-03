# Recording

- Every game entry records the whole session, on every client: host, players and observers all keep their own recording of the room they played in.
- A recording holds everything the server broadcast, whether or not the recording client could perceive it: every utterance of every scene, every voice clip, every room snapshot (players, characters, scenes, expressions, standing groups, ping), the map, its music and every sprite. Nothing is filtered by the recorder's own position, so a recording made in one scene still contains the conversations of scenes that were too far away to hear.
- Recordings live under `recordings/` in the user data directory, one directory per session, named `<room>-<map>-YYYY-MM-DD_HH-mm-ss-SSS` from the room and map display names (local wall clock, milliseconds). Characters illegal in file names are replaced and duplicate names get a counter.

## Directory layout

- `manifest.json`: format version, protocol version, room and map names, wall-clock start and end, playable duration, thumbnail asset path, whether the room synthesized speech, and whether the recording was recovered from an interrupted session.
- `map.json`: the map the room played on, with every image, music and thumbnail path relative to `assets/`.
- `characters.jsonl`: one definition line per character seen during the session, appended when the character first appears.
- `events.jsonl`: one JSON event per line, timestamped in milliseconds from the start: room snapshot, chat line, completed voice clip, voice status stage, and global music ordinal.
- `assets/`: every used asset copied verbatim under its original relative path (map json, thumbnail, scene images, music, character json, sprites, voice samples), so the directory can be played anywhere.
- `voices/<n>.mp3`: every voice clip of the session, encoded as mono MP3 at the recorded sample rate.
- `done`: the finalization marker; its absence means the game did not exit normally.

## Saving

- Recording starts when the play screen is entered and ends when the game is left.
- Events and media reach the disk from a worker pool of two workers: buffered events are appended at least every 2 seconds, asset copies and voice encodes are queued as they appear, and the main thread never waits for file I/O.
- Returning to the main menu explicitly finalizes the recording in the background, without showing the player anything. Quitting the game does the same. Finalizing waits for the last queued job before writing the journal tail, the final manifest and the `done` marker, so a clip still encoding when the player leaves still lands in the package; when that final write fails the directory is kept, and the next launch tries to recover it and lists it unplayable with the corrupt reason only if recovery fails too.
- A crash leaves the directory without `done`; the next launch recovers it by deriving the end time from the last journal event, then treats it like a normal recording.
- At most 20 recordings and 2 GiB in total are kept. Finishing a recording and importing a package prune the oldest recordings first; the newest recording and the one just written are never pruned, so at least one recording always survives.
- On launch and on every return to the main menu, completed recordings whose playable duration is under 3 minutes are removed in the background; the directory currently used by the menu backdrop or a replay is protected. The scan and deletion run on a worker. The launch recovery pass runs before the sweep, so a recording recovered from an interrupted session is swept too; on returning from play the sweep waits until the session recording finished finalizing, because an unfinished directory is left alone. The menu stays black until the sweep and the following rescan settle, so a recording about to be pruned is never listed or chosen as the backdrop.

## Package format

- Exporting writes one self-contained `.manorecord` archive (a ZIP of the directory contents) so any player can import and play it. The archive is staged in a temporary file beside the output and renamed into place only on success, so a failed export never leaves a partial package the player could pick.
- Importing validates the manifest and format version, extracts into a fresh directory under `recordings/` with a unique name, and never trusts archive entry paths. Format version 2 adds music events; version 1 packages stay importable and simply have no recorded music changes.
- Imports and exports use the operating system file pickers; on Android they are the system document picker and its content URIs, which grants access without a storage permission.

## Recording manager

- Reached from the main menu's right column. The left side lists the recordings with room, map and start time; the right side shows the thumbnail (the map thumbnail doubles as the room thumbnail), room name, map name, wall-clock start and end, and duration as minutes and seconds.
- Bottom-left: rename, delete, import, export, sharing one width that fills the left column; the width grows only if a label cannot fit. Bottom-right: play.
- Selecting a recording fades the whole right-hand detail panel out over `0.3` s, swaps its contents at full transparency and fades them in over `0.25` s. The map thumbnail waits for its texture to settle, then fades in over `0.25` s.
- Listing, loading, renaming, deleting, importing and exporting all run on worker threads; the screen shows a reading state until the list arrives.
- Entering the screen stays black instead of fading in while recordings that must no longer appear, such as completed ones under 3 minutes still waiting to be pruned, are still being deleted; the scene transition starts its fade only once that cleanup settles.

## Replay

- Playback enters the same play screen as an observer: no character selection, no speech input, the server panel and its recorded player list and ping are shown as they were, and the present-character list omits observers.
- The timeline sits above the row of play buttons above the dialog box, showing `current s / total s`. Clicking or dragging seeks; while dragging the playback pauses and the state at the target time is prepared on a worker, then playback resumes from the new position.
- A voice that is still sounding at the seek target resumes from the matching offset. Voices are decoded from the recorded `voices/<n>.mp3` files; replay never synthesizes speech on the spot. Each voice is scheduled at the recorded start of its first chunk, not at the time its encode finished, so a slow encode never shifts it on the replay timeline.
- Global music follows the host-published playlist ordinal recorded in the journal: a scene's own track still wins while it plays, and a seek to a position with the same ordinal keeps the current track running instead of restarting it; a different ordinal starts that track from its beginning. Playback stops at the end of the recording and offers play/pause.
- Loading, seeking, state rebuilding and voice decoding all run on background threads; the room shown to the interface only swaps when the new state is ready.
- Returning from replay goes back to the recording manager.

## Main menu background

- When at least one recording exists, the main menu plays a recording behind its controls: only the scene image and the standing sprites, never the dialog box. The sprites use the played stage's sizing and fade out when their character leaves the watched scene, exactly like a character leaving the stage.
- The playable recordings form a rotation bag, `menu_background_queue`: a random entry is drawn and removed each time a backdrop starts, and the bag is rebuilt from every playable recording once it is empty, so each recording plays once per round and the same one never plays twice in a row. A recording that fails to open is dropped from the bag and only retried after another recording took over the backdrop, so a broken package never repeats immediately and never poisons the rotation.
- The recording timeline advances linearly while the watched scene changes every 5 seconds, and the first scene is ranked on the state the start seek landed on, not on the state at the start of the recording. The new scene is preferred in this order: the scene somebody is talking in right now (the one the current subtitle came from, which may be a neighbour of the watched scene), then a scene where players stand or that is adjacent to such a scene, and only then a scene nobody is in; the current scene is never chosen and the random draw is the tie-break inside a tier. If a voice is sounding in the watched scene, the switch waits until the voice ends and then 5 more seconds; a scene that only produced text is watched for 7 seconds after that text.
- A watched-scene switch fades the background and the sprites to black over `0.35` s, changes the scene at full black once the playback re-derived its state, and fades back in over `0.35` s, the same transition the played game uses for a scene change; the menu controls stay above the mask.
- The subtitle belongs to the utterance, not to the watched scene: a switch neither hides the line nor restarts its timer, the line keeps fading in, holding and fading out on its own schedule, and only a newer utterance replaces it. It is drawn above the scene mask, so the black of a scene change never covers a line the audience is reading.
- The latest audible utterance is shown at the bottom as a fading `speaker: text` subtitle instead of in a dialog box; top notices are not shown.
- Music, voices, voice attenuation and the indoor echo are the same as during the game, computed for the watched scene. The backdrop keeps playing after leaving the menu: on every other screen its stage and subtitle are not drawn, while voices, music and watched-scene changes continue. It is released only when the game loading screen opens, a recording is launched from the manager, or the script editor opens.
- Recording directories embed the localized room and map names, so their paths are usually non-ASCII. The engine's OGG and MP3 decoders read the file through the platform layer and decode from memory; libvorbisfile's filename entry points open narrow paths and cannot reach such recordings on Windows; MP3 decoding uses the vcpkg-provided minimp3 directly.
- The main menu stays black until the short-recording sweep settled, the background recording finished loading, its start position has settled, the first watched scene is chosen on that state, and that scene's image and sprites are in VRAM, then fades in together with the background. The start is three seconds before a randomly chosen utterance, so the menu opens just before somebody speaks; only a recording that contains no utterance at all starts at a random position instead, and a recording whose utterances all sit inside the final 30 s starts before the earliest of them. Loading runs on a worker thread and choosing the next recording on its end does not interrupt the visible background. A recording that cannot serve as a backdrop, including one shorter than the 30 s start margin, counts as failed and the rotation moves on.
- Leaving the menu fades that black cover out with the screen transition instead of dropping it in one frame; the cover is committed before the frame's UI draw so the transition alpha and the mask never fall out of sync by a frame.
- Every collected library scan or mutation reconciles the backdrop through one helper: entering the menu, a finished session recording, and deleting, renaming, importing or exporting from the recording manager. The bag loses every directory the library no longer offers and the one playing now. When the playing recording disappears, it is released at once and the next rotation entry starts right away; when nothing playable is left, the menu plays no recording at all, keeping plain black while the cover fades in instead of freezing the last frame.
- A backdrop releases only the audio it started: the playback that played it lets the engine fade its own track out and stop the voices it appended, while a track or a voice another recording or the live game started in the meantime keeps playing. Tearing down a recording whose successor already spoke therefore never cuts that successor off. The reverse holds too: a session left while the backdrop plays releases only its own voices and its room thumbnail, so the backdrop keeps its audio and textures and returning to the menu never blacks out or reloads the background.
- Reading a package that disappeared while it plays degrades to a skipped voice or a missing texture, never to a crash; a backdrop that ends with no successor is released like a deleted one.

## Threading rule

- Recording capture itself is cheap and runs on the direct caller; journalling, asset copying, MP3 encoding, library scans, package import and export, playback loading and seeking all run on worker threads. Apart from the initial manifest and map writes made when a recording starts, no file read or write of the recording feature happens on the main thread; a character definition reaches the journal from its worker too.
