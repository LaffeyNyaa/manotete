#ifndef MANOTETE_GAME_UI_INTERACTIVITY_SCOPE_H
#define MANOTETE_GAME_UI_INTERACTIVITY_SCOPE_H

#include "manotete/engine/ui/frame.h"

namespace manotete::game::ui {
/// Turns the frame's interactivity off for one scope and restores it on exit,
/// so every screen that opens a modal or full-screen panel closes the layers
/// beneath it through the same guard, and a call that throws before restoring
/// cannot leave every later frame non-interactive.
struct interactivity_scope {
    engine::ui::frame &frame;
    bool restore;

    interactivity_scope(engine::ui::frame &target, bool value)
        : frame(target), restore(target.focus().interactive()) {
        frame.focus().set_interactive(value);
    }

    ~interactivity_scope() { frame.focus().set_interactive(restore); }

    interactivity_scope(const interactivity_scope &) = delete;
    interactivity_scope &operator=(const interactivity_scope &) = delete;
    interactivity_scope(interactivity_scope &&) = delete;
    interactivity_scope &operator=(interactivity_scope &&) = delete;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_INTERACTIVITY_SCOPE_H
