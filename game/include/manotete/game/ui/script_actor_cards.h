#ifndef MANOTETE_GAME_UI_SCRIPT_ACTOR_CARDS_H
#define MANOTETE_GAME_UI_SCRIPT_ACTOR_CARDS_H

#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/ui/script_edit_panels.h"

namespace manotete::game::core {
class game;
}

namespace manotete::game::data {
struct script_actor;
struct script_line;
} // namespace manotete::game::data

namespace manotete::game::ui {
struct script_state;

using engine::ui::frame;
using engine::ui::rect;

/// The speaker cards of the script editor's left column: the cached dropdown
/// label lists and the cards that draw and edit a line's speaking characters.
class script_actor_cards {
  public:
    /// Gap between a speaker card's field label and its dropdown.
    static constexpr float speaker_label_gap = 8.0F;

    static constexpr float speaker_card_padding_x = 12.0F;
    static constexpr float speaker_card_padding_top = 10.0F;
    static constexpr float speaker_card_padding_bottom = 12.0F;
    static constexpr float speaker_card_header_height = 38.0F;
    static constexpr float speaker_card_header_gap = 8.0F;
    static constexpr float speaker_card_field_height = 37.5F;
    static constexpr float speaker_card_field_gap = 6.0F;
    static constexpr float speaker_card_margin_bottom = 12.0F;
    static constexpr float speaker_add_button_padding = 14.0F;
    static constexpr float speaker_add_button_height = 36.0F;
    static constexpr float speaker_add_button_margin_top = 8.0F;
    static constexpr float speaker_left_padding_bottom = 14.0F;

    /// How many characters' expression lists the speaker cards keep at once.
    /// The stage shows at most three speakers, so the cache survives a line
    /// that mixes their expressions without evicting one still on screen.
    static constexpr std::size_t speaker_expression_cache_limit = 8;

    /// Position encoding of the center slot; a lone actor always stores it so
    /// the data matches the single option its disabled dropdown shows.
    static constexpr int speaker_lone_actor_position = 0;

    /// Which dropdown of a speaker card is drawn: the field index and how many
    /// actors stand on the line, which together decide its options. A struct
    /// so the two counts cannot trade places.
    struct actor_field_place {
        std::size_t field = 0;
        std::size_t actors = 0;
    };

    /// Everything one speaker card needs that is measured once per column
    /// draw.
    struct speaker_card_style {
        std::array<std::string_view, script_edit::actor_fields> field_labels;
        std::array<float, script_edit::actor_fields> field_label_widths;
        const std::vector<std::string> *character_options;
        const std::vector<std::string> *position_options;
        engine::ui::text_style field_label_style;
        engine::ui::text_style title_style;
        std::string_view remove_label;
        float remove_width;
        float alpha;
        engine::ui::rect view;
    };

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
                                   const speaker_card_style &style,
                                   const rect &content, float &y);

  private:
    /// The selected option of one card field.
    /// @throws std::bad_alloc when allocating state or buffers.
    static int field_selected(core::game &game, script_state &state,
                              const data::script_actor &actor,
                              const actor_field_place &place,
                              const std::vector<std::string> *&expressions);

    /// One labelled dropdown row of a speaker card.
    /// @throws std::bad_alloc when allocating state or buffers.
    static void draw_field(core::game &game, frame &frame, script_state &state,
                           data::script_line &line, std::size_t row,
                           const actor_field_place &place, const rect &inner,
                           float field_y, const speaker_card_style &style);

    /// One speaker card; reports whether the card was removed.
    /// @throws std::bad_alloc when allocating state or buffers.
    static bool draw_card(core::game &game, frame &frame, script_state &state,
                          data::script_line &line, std::size_t row,
                          std::size_t actors, const speaker_card_style &style,
                          const rect &content, float y);

    /// The expression labels of one character, cached per character.
    /// @throws std::bad_alloc when allocating state or buffers.
    static const std::vector<std::string> &
    expression_options(script_state &view, core::game &game,
                       std::string_view character_id);
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_SCRIPT_ACTOR_CARDS_H
