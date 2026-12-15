#ifndef MANOTETE_GAME_UI_SCRIPT_EDIT_SPEAKER_CARDS_H
#define MANOTETE_GAME_UI_SCRIPT_EDIT_SPEAKER_CARDS_H

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/state.h"
#include "manotete/game/data/model.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui::script_edit {
using engine::ui::frame_state;
using engine::ui::rect;

/** Width the props rows and the speaker cards give their field label. */
inline constexpr float label_column = 56.0F;

/** Distance the dropdown arrow keeps from the panel edge of a narrow prop row;
    the speaker cards share it so their arrows line up with the rows above. */
inline constexpr float arrow_margin_tight = 2.0F;

/** The cache key of a character list that opens with `first`, so the speaker
    menus share one recipe and a list is rebuilt only when the library, its
    labels or the language change. */
std::uint64_t
character_list_key(std::string_view first,
                   const std::vector<data::character> &characters);

std::vector<std::string>
character_list_options(std::string_view first,
                       const std::vector<data::character> &characters);

/** Height one speaker card occupies in the left column, including the gap the
    next card keeps below it. */
float actor_card_band_height();

/** Height the left column reserves below its scrolling content for the add
    speaker button, so the button never scrolls. */
float add_actor_band_height();

/** Draws the speaking-character cards below the props block; `y` is the column
    cursor, which the cards advance. `view` is the scroll region clipping them,
    so a card's dropdown closes once its control scrolls out of sight. */
void draw_actors(core::state &game, frame_state &frame, const rect &view,
                 script_state &state, float alpha, const rect &content,
                 float &y);

/** Where the add-speaker button sits in the column footer: the band's left
   edge, its width and the column bottom it rests on. A struct so the three
    distances cannot trade places at the call site. */
struct add_actor_place {
    float x = 0.0F;
    float width = 0.0F;
    float bottom = 0.0F;
};

void draw_add_actor(core::state &game, frame_state &frame, script_state &state,
                    float alpha, const add_actor_place &place);
} // namespace manotete::game::ui::script_edit

#endif // MANOTETE_GAME_UI_SCRIPT_EDIT_SPEAKER_CARDS_H
