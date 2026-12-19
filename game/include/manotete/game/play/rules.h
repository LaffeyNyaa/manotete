#ifndef MANOTETE_GAME_PLAY_RULES_H
#define MANOTETE_GAME_PLAY_RULES_H

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

#include "manotete/game/core/state.h"
#include "manotete/game/play/room.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::play {
/// Current scene of the local listener; empty when it stands in no scene.
std::optional<std::int32_t> current_scene(const room &target);

/// Expression index of a player clamped to the available range.
std::uint32_t current_expression(const player &target);

/// Sprite path of an expression, clamped to the available range. The path
/// lives in the player's character data, so the reference costs no copy and
/// stays valid as long as that player is part of the room.
const std::string &expression_path(const player &target,
                                   std::uint32_t expression);

/// Whether the sprite drawn for one expression keeps the humanoid full-height
/// framing: the expression's own flag decides, and an index the character no
/// longer has — a stale fade against a reloaded list — reads the entry the
/// stage actually draws, while an empty list falls back to the legacy
/// character-level flag.
bool expression_humanoid(const player &target, std::uint32_t expression);

/// Where a group of `members` standing sprites places its `slot`-th member.
/// A struct so a caller can never hand the slot count where the slot is
/// meant.
struct standing_layout {
    std::size_t members = 0;
    std::size_t slot = 0;
};

/// How a stored script position stands among `members` actors. A struct so
/// the member count and the stored position never trade places.
struct actor_placement {
    std::size_t members = 0;
    int position = 0;
};

/// Horizontal center of one standing sprite among `members`, whose slots run
/// from left to right. A lone sprite stands centered, a pair takes the closer
/// inner sides and a trio spreads wider.
float standing_x(const standing_layout &group);

/// The standing slot a script actor's stored position takes among `members`
/// actors: the script stores a center as `0`, a left as `1` and a right as `2`,
/// while a pair has no center slot, so a stored center reads as its left side.
/// The editor preview and the playback both stand actors through this mapping,
/// so a script plays with the picture it was written with.
std::size_t script_actor_slot(const actor_placement &placement);

void close_menus(ui::play_state &play);

/// Closes all play menus and panels, reporting whether a layer was open.
bool close_layers(ui::play_state &play);

/// Closes all play layers and stops the history voice they started.
bool close_layers(core::state &game);

/// Releases everything the play screen holds, including its history voice.
void reset(core::state &game);
} // namespace manotete::game::play

#endif // MANOTETE_GAME_PLAY_RULES_H
