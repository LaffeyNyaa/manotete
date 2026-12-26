#ifndef MANOTETE_GAME_UI_MAP_MUSIC_MODAL_H
#define MANOTETE_GAME_UI_MAP_MUSIC_MODAL_H

#include <cstddef>
#include <string_view>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/ui/map_music_internal_types.h"

namespace manotete::game::ui::detail {
using engine::ui::frame;
using engine::ui::rect;
using engine::ui::widget_id;

/// The map editor's music modal: the playlist rows and their global, preview
/// and delete buttons, the measured column boxes they share, and the preview
/// that owns the audible track while it runs.
struct map_music_modal {
    /// Starts or stops the preview of one playlist entry, claiming the audible
    /// track so the music director's own track survives the editor.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param index Zero-based index into the surrounding list.
    static void toggle_preview(core::game &game, std::size_t index);

    /// Removes one playlist entry, its file and its preview when it was open.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param index Zero-based index into the surrounding list.
    /// @throws std::bad_alloc when allocating state or buffers.
    static void delete_track(core::game &game, std::size_t index);

    /// Flips whether one playlist entry plays globally, and saves the map.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param index Zero-based index into the surrounding list.
    static void toggle_global(core::game &game, std::size_t index);

    /// Stops the preview once the audio device reports the track failed.
    /// @param game Game services supplying state, settings and engine handles.
    static void sync_preview(core::game &game);

    /// Draws a button whose three color steps are given by the caller, so the
    /// stop and delete faces can pair theme steps the plain button states never
    /// mix. `engaged` names the tier pair's lit state; a button without one
    /// passes equal tiers and the blend never moves.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param id Widget identifier carrying pressed state across frames.
    /// @param box Rectangle the widget occupies in logical pixels.
    /// @param text Borrowed UTF-8 text; must outlive the call.
    /// @param pair Read-only button_pair borrowed for the call.
    /// @param engaged True to enable engaged; false to leave it off.
    /// @param opacity Clamped fade opacity in 0 to 1.
    /// @return True when the button was clicked; false otherwise.
    /// @throws std::bad_alloc when drawing, formatting or allocating state.
    static bool color_button(frame &frame, widget_id id, const rect &box,
                             std::string_view text, const button_pair &pair,
                             bool engaged, float opacity);

    /// The idle and engaged tiers of the preview button.
    /// @return Both complete color tiers of the preview button.
    static button_pair preview_button_pair();

    /// The idle and engaged tiers of the delete button, which has one scheme.
    /// @return Both complete color tiers of the delete button.
    static button_pair delete_button_pair();

    /// The three column anchors and control boxes of one row.
    /// @param row Row rectangle in logical pixels.
    /// @return The measured boxes of the row.
    static music_row_boxes measure_row_boxes(const rect &row);

    /// Measures the modal shell from the row count.
    /// @param count Number of playlist rows the map holds.
    /// @return The measured shell, chrome and row heights.
    static music_modal_layout measure_modal(std::size_t count);

    /// Draws the column captions, the scrolling rows and the empty hint.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param map_data Mutable map entity whose fields and files are updated.
    /// @param content Inner content rectangle, excluding panel padding.
    /// @param layout The modal layout measured for this frame.
    /// @param opacity Clamped fade opacity in 0 to 1.
    static void draw_header_and_rows(frame &frame, core::game &game,
                                     const data::map &map_data,
                                     const rect &content,
                                     const music_modal_layout &layout,
                                     float opacity);

    /// Draws one playlist row: its name, the global checkbox and the preview
    /// and delete buttons.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param map_data Mutable map entity whose fields and files are updated.
    /// @param index Zero-based index into the surrounding list.
    /// @param row Row rectangle in logical pixels.
    /// @param opacity Clamped fade opacity in 0 to 1.
    static void draw_row(frame &frame, core::game &game,
                         const data::map &map_data, std::size_t index,
                         const rect &row, float opacity);
};
} // namespace manotete::game::ui::detail

#endif // MANOTETE_GAME_UI_MAP_MUSIC_MODAL_H
