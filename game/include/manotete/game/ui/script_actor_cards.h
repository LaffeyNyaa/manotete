#ifndef MANOTETE_GAME_UI_SCRIPT_ACTOR_CARDS_H
#define MANOTETE_GAME_UI_SCRIPT_ACTOR_CARDS_H

#include <cstddef>
#include <string>
#include <vector>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/ui/script_edit_columns_actors_internal_types.h"

namespace manotete::game::core {
class game;
}

namespace manotete::game::data {
struct script_actor;
struct script_line;
} // namespace manotete::game::data

namespace manotete::game::ui {
struct script_state;
}

namespace manotete::game::ui::detail {
using engine::ui::frame;
using engine::ui::rect;

/// The speaker cards of the script editor's left column: the cached dropdown
/// label lists and the cards that draw and edit a line's speaking characters.
class script_actor_cards {
  public:
    /// Height one speaker card occupies, without the gap below it.
    /// @return Total card height in dp.
    static float actor_card_height();

    /// The character labels of the speaker card dropdowns, cached per cast.
    /// @param view View state read and updated for this frame.
    /// @param game Game services supplying state, settings and engine handles.
    /// @return Borrowed list, valid until the next change of cast or language.
    ///
    /// @throws std::bad_alloc when allocating state or buffers.
    static const std::vector<std::string> &character_options(script_state &view,
                                                             core::game &game);

    /// The position labels the current number of speakers offers.
    /// @param view View state read and updated for this frame.
    /// @param actors Number of speakers on the line.
    /// @return Borrowed list, valid until the next change of count or language.
    ///
    /// @throws std::bad_alloc when allocating state or buffers.
    static const std::vector<std::string> &position_options(script_state &view,
                                                            std::size_t actors);

    /// Draws one line's speaker cards, advancing the column cursor in `y`.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param state Mutable state updated during the call.
    /// @param line Line whose speakers are drawn and edited.
    /// @param actors Number of speaker cards on the line.
    /// @param style Measured style shared by every card of the column.
    /// @param content Inner content rectangle, excluding panel padding.
    /// @param y Vertical cursor in logical pixels, advanced by the call.
    ///
    /// @throws std::exception when a called operation fails or allocates.
    static void draw_speaker_cards(core::game &game, frame &frame,
                                   script_state &state, data::script_line &line,
                                   std::size_t actors,
                                   const script_edit::speaker_card_style &style,
                                   const rect &content, float &y);

  private:
    /// The selected option of one card field.
    /// @throws std::bad_alloc when allocating state or buffers.
    static int field_selected(core::game &game, script_state &state,
                              const data::script_actor &actor,
                              const script_edit::actor_field_place &place,
                              const std::vector<std::string> *&expressions);

    /// One labelled dropdown row of a speaker card.
    /// @throws std::bad_alloc when allocating state or buffers.
    static void draw_field(core::game &game, frame &frame, script_state &state,
                           data::script_line &line, std::size_t row,
                           const script_edit::actor_field_place &place,
                           const rect &inner, float field_y,
                           const script_edit::speaker_card_style &style);

    /// One speaker card; reports whether the card was removed.
    /// @throws std::bad_alloc when allocating state or buffers.
    static bool draw_card(core::game &game, frame &frame, script_state &state,
                          data::script_line &line, std::size_t row,
                          std::size_t actors,
                          const script_edit::speaker_card_style &style,
                          const rect &content, float y);

    /// The expression labels of one character, cached per character.
    /// @throws std::bad_alloc when allocating state or buffers.
    static const std::vector<std::string> &
    expression_options(script_state &view, core::game &game,
                       std::string_view character_id);
};
} // namespace manotete::game::ui::detail

#endif // MANOTETE_GAME_UI_SCRIPT_ACTOR_CARDS_H
