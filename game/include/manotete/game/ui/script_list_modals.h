#ifndef MANOTETE_GAME_UI_SCRIPT_LIST_MODALS_H
#define MANOTETE_GAME_UI_SCRIPT_LIST_MODALS_H

namespace manotete::game::core {
class game;
}

namespace manotete::engine::ui {
class frame;
}

namespace manotete::game::ui {
struct script_state;

namespace script_list {
struct script_list_modals_helpers {
    static void request_create(script_state &state);
};
} // namespace script_list
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_SCRIPT_LIST_MODALS_H
