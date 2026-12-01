# Game concept

- The visuals are 2D, but every scene maps to a 3D coordinate.
- Each player has a listener in 3D space for audio, and player voice plays in that space.
- An observer is a player without a character: it has a listener like everyone else, occupies a room slot, and can only perceive what reaches that listener. Other players cannot perceive observers.
- Every game entry is recorded automatically. A recording is self-contained and keeps the whole room, not only what the recording client could perceive, so it can be replayed from any observer position and handed to other players.
- The main menu can play a recording as its background; it uses the same playback data and audio attenuation as a replay.
- The host chooses the global music track by playlist index and sends only the index, never a playback position; clients follow it and replay keeps the track running across a seek when the recorded index is unchanged. A scene's own music still takes priority while it plays.
- Music is decoded on a background thread into a bounded ring buffer; the mix callback only applies the shared source gain and clamped Music volume and linearly resamples from it, matching preview and export without startup gain smoothing, so starting or switching tracks never blocks a frame.
- Entering a scene snaps the listener's position and angle to that scene's position and angle.
- Voice is audible only within a short radius; it fades linearly with distance and is silent past the limit, so players must be near the speaker to hear them.
- A voice never carries between floors, neither upward nor downward: a ceiling blocks speech completely. Positions sort into floors by their y at the scene floor spacing, so an utterance between two floors is imperceptible everywhere — no audio, no dialog text, no history entry and no notice.
- Voice heard from another scene always passes through a wall: it is muffled and carries a dark, decaying reverberation. When the speaker's own scene enables `Indoor echo`, the muffled voice also keeps that scene's discrete echo, so the reverb of the room it was spoken in survives the wall. This effect is always enabled and applies only to voice, never to music.
- A scene can enable `Indoor echo`; when the listener and the speaker are both in the same scene that enables it, the voice carries a clearly separated, decaying discrete echo (~70 ms between repeats) with a short diffuse body, following voice volume and distance instead of the wall effect. The repeats start after the dry voice so the echo never masks it. A same-scene voice uses only one of the two effects, while a voice across scenes keeps the wall effect and adds the source scene's echo when it echoes.
