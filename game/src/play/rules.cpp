#include "mano/game/play/rules.h"

#include <cstdint>
#include <string>

#include "mano/engine/core/utf8.h"

#include "mano/game/core/state.h"
#include "mano/game/play/driver.h"
#include "mano/game/play/room.h"

namespace mano::game::play {

std::int32_t current_scene(const room &target) {
    return target.current_scene();
}

std::uint32_t current_expression(const player &target) {
    const std::size_t count = target.character.expressions.size();

    if (count == 0) {
        return 0;
    }

    return target.info.expression < static_cast<std::uint32_t>(count)
               ? target.info.expression
               : static_cast<std::uint32_t>(count - 1);
}

const std::string &expression_path(const player &target,
                                   std::uint32_t expression_data) {
    if (target.character.expressions.empty()) {
        static const std::string none;
        return none;
    }

    const std::size_t count = target.character.expressions.size();

    if (expression_data >= count) {
        expression_data = static_cast<std::uint32_t>(count - 1);
    }

    return target.character.expressions[expression_data].path;
}

float standing_x(std::size_t members, std::size_t slot) {
    if (members <= 1) {
        return 0.5f;
    }

    if (members == 2) {
        return slot == 0 ? 0.25f : 0.75f;
    }

    return slot == 0 ? 0.15f : (slot == 1 ? 0.5f : 0.85f);
}

std::size_t utf8_count(const char *text) {
    return engine::core::utf8_count(text);
}

void utf8_prefix(const char *text, std::size_t count, char *out,
                 std::size_t capacity) {
    engine::core::utf8_prefix(text, count, out, capacity);
}

void close_menus(ui::play_state &play) {
    play.move_menu_open = false;
    play.stand_menu_open = false;
    play.expression_menu_open = false;
    play.tone_menu_open = false;
    play.preset_menu_open = false;
    play.teleport_menu_open = false;
}

bool close_layers(ui::play_state &play) {
    const bool open = play.move_menu_open || play.stand_menu_open ||
                      play.expression_menu_open || play.tone_menu_open ||
                      play.preset_menu_open || play.teleport_menu_open ||
                      play.history_open || play.characters_open ||
                      play.server_open || play.admin_open;

    close_menus(play);
    play.history_open = false;
    play.characters_open = false;
    play.server_open = false;
    play.admin_open = false;
    play.admin_password.clear();

    return open;
}

bool close_layers(core::state &game) {
    if (game.active_driver != nullptr) {
        game.active_driver->stop_history_voice();
    }

    return game.play_view != nullptr && close_layers(*game.play_view);
}

void reset(core::state &game) {
    if (game.active_driver != nullptr) {
        game.active_driver->stop_history_voice();
    }

    game.play_view.reset();
}

} // namespace mano::game::play
