#ifndef MANOTETE_GAME_PLAY_MUSIC_INTERNAL_TYPES_H
#define MANOTETE_GAME_PLAY_MUSIC_INTERNAL_TYPES_H

namespace manotete::game::play {
/// Which track the director treats as live: its own scene's music or a playlist
/// entry, and whether it loops. The two are always handed over together, and a
/// swap still starts the right file while remembering the wrong rule, so the
/// next advance loops or restarts the wrong track.
struct selection {
    bool scene = false;
    bool loop = false;
};

/// What happened to the audible global track this frame. Four independent flags
/// arrived one after another, so every permutation of a call compiled and
/// picked a different recovery path.
struct track_facts {
    bool loop = false;
    bool failed = false;
    bool ended = false;
    bool advanced = false;
};
} // namespace manotete::game::play

#endif // MANOTETE_GAME_PLAY_MUSIC_INTERNAL_TYPES_H
