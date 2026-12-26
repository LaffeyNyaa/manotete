#ifndef MANOTETE_GAME_UI_ONLINE_VOICES_WINDOW_INTERNAL_TYPES_H
#define MANOTETE_GAME_UI_ONLINE_VOICES_WINDOW_INTERNAL_TYPES_H

namespace manotete::game::ui {
/// The list height and fade of the voices panel, bundled so the two adjacent
/// floats cannot trade places at a call site.
struct voice_list_layout {
    float list_height;
    float opacity;
};

/// The outer height and inner list height of the voices popup, bundled so the
/// two adjacent floats cannot trade places at a call site.
struct voice_popup_size {
    float height;
    float list_height;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_ONLINE_VOICES_WINDOW_INTERNAL_TYPES_H
