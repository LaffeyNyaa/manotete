#include "manotete/game/ui/interactivity_scope.h"

namespace manotete::game::ui {
interactivity_scope::interactivity_scope(engine::ui::frame &target, bool value)
    : frame(target), restore(target.focus().interactive()) {
    frame.focus().set_interactive(value);
}

interactivity_scope::~interactivity_scope() {
    frame.focus().set_interactive(restore);
}
} // namespace manotete::game::ui
