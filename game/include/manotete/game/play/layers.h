#ifndef MANOTETE_GAME_PLAY_LAYERS_H
#define MANOTETE_GAME_PLAY_LAYERS_H

#include <array>
#include <cstddef>
#include <cstdint>

#include "manotete/game/ui/play_view.h"

namespace manotete::game::play {
/** What a switchable layer of the play screen is: an option menu, a side
    panel, or a modal that owns its own close path. */
enum class play_layer_kind : std::uint8_t { Menu = 0, Panel, Modal };

/** One switchable layer, its open flag and the fade that keeps it drawn while
    it closes. The table below is the only place a layer is registered, so a
    new panel, menu or modal reaches every query and close path at once. */
struct play_layer_rule {
    bool ui::play_state::*open;
    ui::fade ui::play_state::*visibility;
    play_layer_kind kind;
};

extern const std::array<play_layer_rule, 18> play_layer_rules;

bool play_layer_open(const ui::play_state &state, const play_layer_rule &rule);

/** Whether one layer is open or still visible while its fade runs out. */
bool play_layer_visible(const ui::play_state &state,
                        const play_layer_rule &rule);

/** Whether any layer's open flag is set. */
bool any_play_layer_open(const ui::play_state &state);

bool any_play_layer_open(const ui::play_state &state, play_layer_kind kind);

/** Whether any layer is open or still visible while its fade runs out. */
bool any_play_layer_visible(const ui::play_state &state);
} // namespace manotete::game::play

#endif // MANOTETE_GAME_PLAY_LAYERS_H
