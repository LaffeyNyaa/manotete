#ifndef MANOTETE_GAME_UI_SCRIPT_EDIT_VOICE_PREVIEW_H
#define MANOTETE_GAME_UI_SCRIPT_EDIT_VOICE_PREVIEW_H

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"

namespace manotete::game::core {
class game;
}

namespace manotete::game::data {
struct script_line;
}

namespace manotete::game::ui {
struct script_state;

namespace script_edit {
/// The scene a previewed voice is heard in, so the audition carries the same
/// reverberation the played stage would apply to it.
struct voice_scene {
    std::optional<int> index;
    bool indoor_echo = false;
};

/// The band `draw_voice_actions` occupies, gaps included. The panel needs its
/// scroll height before it draws, so the file laying these rows out reports it
/// instead of the panel guessing at the geometry.
float voice_actions_height();
} // namespace script_edit
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_SCRIPT_EDIT_VOICE_PREVIEW_H
