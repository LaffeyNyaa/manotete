#ifndef MANOTETE_GAME_UI_PLAY_OPTION_ROWS_H
#define MANOTETE_GAME_UI_PLAY_OPTION_ROWS_H

#include <vector>

#include "manotete/game/play/room.h"
#include "manotete/game/ui/play_view_types.h"

namespace manotete::game::ui {
class play_view;
}

namespace manotete::game::ui::detail {
/// Builds the rows of one play option menu: the labels are copied out of the
/// room the moment the menu opens, so a scene change under a fading menu cannot
/// swap the options the player is aiming at.
class play_option_rows {
  public:
    /// Every scene the local player's scene leads to, or one disabled row when
    /// the scene has no neighbour.
    /// @param room Room state providing players, roles and history.
    /// @param rows Row list the new rows are appended to.
    /// @throws std::bad_alloc when copying a label allocates.
    static void build_move(const play::room &room,
                           std::vector<menu_option_row> &rows);

    /// The way back to standing alone and one row per character the local
    /// player may join, skipping observers and groups already at three.
    /// @param room Room state providing players, roles and history.
    /// @param rows Row list the new rows are appended to.
    /// @throws std::bad_alloc when copying a label allocates.
    static void build_stand(const play::room &room,
                            std::vector<menu_option_row> &rows);

    /// The local character's expressions, with the current one disabled like
    /// a selected option.
    /// @param room Room state providing players, roles and history.
    /// @param rows Row list the new rows are appended to.
    /// @throws std::bad_alloc when copying a label allocates.
    static void build_expression(const play::room &room,
                                 std::vector<menu_option_row> &rows);

    /// The local character's canned utterances in their configured order; one
    /// row sends that preset with its recorded voice.
    /// @param room Room state providing players, roles and history.
    /// @param rows Row list the new rows are appended to.
    /// @throws std::bad_alloc when copying a label allocates.
    static void build_preset(const play::room &room,
                             std::vector<menu_option_row> &rows);

    /// Every presence an observer can watch: played characters and the
    /// unplayed unique roles, each followed by its player.
    /// @param room Room state providing players, roles and history.
    /// @param rows Row list the new rows are appended to.
    /// @throws std::bad_alloc when copying a label allocates.
    static void build_teleport(const play::room &room,
                               std::vector<menu_option_row> &rows);

    /// The selectable tones, with the tone the player already picked disabled
    /// like the active expression.
    /// @param state Read-only state consulted for this frame.
    /// @param rows Row list the new rows are appended to.
    /// @throws std::bad_alloc when copying a label allocates.
    static void build_tone(const play_view &state,
                           std::vector<menu_option_row> &rows);
};
} // namespace manotete::game::ui::detail

#endif // MANOTETE_GAME_UI_PLAY_OPTION_ROWS_H
