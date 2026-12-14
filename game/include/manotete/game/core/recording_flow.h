#ifndef MANOTETE_GAME_CORE_RECORDING_FLOW_H
#define MANOTETE_GAME_CORE_RECORDING_FLOW_H

namespace manotete::game::core {
struct state;

/** Reconciles the menu backdrop with the recordings the library lists: the
    rotation loses every directory that is gone, a backdrop whose own recording
    was deleted stops its playback, voices and music at once, and the next
    recording starts right away when the rotation still holds one. Every caller
    that collects a library scan or a library mutation calls this one helper,
    so a stale rotation cannot be forgotten somewhere. */
void sync_menu_background_library(state &game);
} // namespace manotete::game::core

#endif // MANOTETE_GAME_CORE_RECORDING_FLOW_H
