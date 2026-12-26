#ifndef MANOTETE_GAME_UI_PLAY_PANELS_INTERNAL_TYPES_H
#define MANOTETE_GAME_UI_PLAY_PANELS_INTERNAL_TYPES_H
#include <string_view>

#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/play_view.h"

namespace manotete::game::ui {
/// The body of one play panel; every panel receives the view it draws from.
using modal_draw = void (play_view::*)(core::game &, frame &, bool);

/// One fade-driven overlay of the play screen: the fade that carries its
/// opacity and the flag that keeps it open, so the frame pass sets one target
/// and advances one fade per row instead of repeating each pair.
struct overlay_entry {
    fade *value;
    const bool *open;
};

/// A play panel drawn through `draw_panel`; the rows keep the order the panels
/// stack in, which decides which one covers the others.
struct panel_entry {
    const fade *value;
    bool *open;
    std::string_view title;
    panel_body body;
};

/// A play modal queued into `frame.popups` while it fades; the flag is copied
/// as the frame queues it, so a modal opened by a panel that closes on the same
/// frame still draws with that frame's interactivity.
struct modal_entry {
    const fade *value;
    const bool *open;
    modal_draw draw;
};

/// One scrolling region of the play screen, the fade that carries it and the
/// flag that keeps it open. The offset lives in the engine's widget state keyed
/// by id, so a window that closed keeps the position its list was at and opens
/// again somewhere in the middle of content whose order may no longer mean
/// anything.
struct scroll_region {
    const fade *value;
    const bool *open;
    engine::ui::widget_id id;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_PLAY_PANELS_INTERNAL_TYPES_H
