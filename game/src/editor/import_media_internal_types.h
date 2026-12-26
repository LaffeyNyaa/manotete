#ifndef MANOTETE_GAME_EDITOR_IMPORT_MEDIA_INTERNAL_TYPES_H
#define MANOTETE_GAME_EDITOR_IMPORT_MEDIA_INTERNAL_TYPES_H

namespace manotete::game::editor {
/// Which rejection rules a voice import applies: a character sample is held to
/// all three, while a preset or script line skips the duration window.
struct voice_rules {
    bool check_size = false;
    bool check_duration = false;
    bool check_rate = false;
};
} // namespace manotete::game::editor

#endif // MANOTETE_GAME_EDITOR_IMPORT_MEDIA_INTERNAL_TYPES_H
