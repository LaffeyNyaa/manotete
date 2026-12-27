#ifndef MANOTETE_GAME_UI_MAP_MUSIC_MODAL_H
#define MANOTETE_GAME_UI_MAP_MUSIC_MODAL_H

#include <cstddef>
#include <string_view>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"

namespace manotete::game::ui {
using engine::ui::color;
using engine::ui::frame;
using engine::ui::rect;
using engine::ui::widget_id;

/// The map editor's music modal: the playlist rows and their global, preview
/// and delete buttons, the measured column boxes they share, and the preview
/// that owns the audible track while it runs.
struct map_music_modal {
    /// Width of the music modal, fixed so its columns never change share.
    static constexpr float music_panel_width = 560.0F;

    /// The margin the dialog keeps from every edge of the window, so a window
    /// shorter than the wanted panel clamps its list instead of pushing the
    /// footer and the rows off screen.
    static constexpr float music_modal_margin = 12.0F;

    /// The rows the modal's chrome is laid out from, measured from the
    /// dialog's content edge.
    static constexpr float music_content_title_height = 80.0F;

    static constexpr float music_header_top = 8.0F;
    static constexpr float music_bar_header_height = 36.0F;
    static constexpr float music_head_top = 56.0F;
    static constexpr float music_head_height = 24.0F;
    static constexpr float music_list_top = 88.0F;
    static constexpr float music_list_max_height = 320.0F;
    static constexpr float music_row_height = 36.0F;
    static constexpr float music_row_pitch = 44.0F;
    static constexpr float music_row_inset = 8.0F;
    static constexpr float music_column_gap = 8.0F;
    static constexpr float music_preview_width = 78.0F;
    static constexpr float music_delete_width = 28.0F;
    static constexpr float music_global_width = 24.0F;
    static constexpr float music_empty_top = 34.0F;
    static constexpr float music_empty_height = 26.0F;
    static constexpr float music_footer_gap = 16.0F;
    static constexpr float music_button_height = 34.0F;
    static constexpr int music_head_size = 14;
    static constexpr float music_hover_speed = 8.0F;

    /// The map editor's music preview as the owner of the audible track; its
    /// address is the identity, so the preview only stops the track it started
    /// and the music director's own background music survives the editor's
    /// teardown.
    static constexpr char music_preview_owner = 0;

    /// Column anchors and control boxes of one music row.
    struct music_row_boxes {
        float global_x = 0.0F;
        float preview_x = 0.0F;
        float delete_x = 0.0F;
        rect global_box;
        rect preview_box;
        rect delete_box;
    };

    /// Pure measurements of the music modal shell, header, list and footer.
    struct music_modal_layout {
        float shell_height = 0.0F;
        float chrome = 0.0F;
        float rows_height = 0.0F;
        float list_height = 0.0F;
        float rows_width = 0.0F;
        float head_y = 0.0F;
        float global_x = 0.0F;
        float footer_y = 0.0F;
        rect list_box;
        rect add_box;
        rect name_head;
        rect close_box;
    };

    /// The face and line color steps of one button, so the resting, hover and
    /// press variants travel together instead of trading places in a long
    /// parameter list.
    struct button_scheme {
        color face;
        color hover_face;
        color press_face;
        color line;
        color hover_line;
        color press_line;
        color tint;
    };

    /// Both complete color tiers of a mode button, bundled so the idle and
    /// engaged steps can never trade places: the face glides between the tiers
    /// when the engaged flag flips instead of snapping on the swap frame.
    struct button_pair {
        button_scheme idle;
        button_scheme engaged;
    };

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
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_MAP_MUSIC_MODAL_H
