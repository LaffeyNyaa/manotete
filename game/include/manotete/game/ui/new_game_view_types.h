#ifndef MANOTETE_GAME_UI_NEW_GAME_VIEW_TYPES_H
#define MANOTETE_GAME_UI_NEW_GAME_VIEW_TYPES_H

namespace manotete::game::ui {
/// Derived readiness and selection flags of the new-game page; bundled so
/// adjacent booleans cannot trade places at a call site.
struct new_game_page_flags {
    bool modal_open = false;
    bool assets_ready = false;
    bool map_selected = false;
    bool map_has_scenes = false;
    bool ready = false;
    float reveal = 0.0F;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_NEW_GAME_VIEW_TYPES_H
