#ifndef MANOTETE_GAME_UI_MAP_MUSIC_INTERNAL_TYPES_H
#define MANOTETE_GAME_UI_MAP_MUSIC_INTERNAL_TYPES_H

#include "manotete/engine/ui/types.h"

namespace manotete::game::ui {
using engine::ui::color;
using engine::ui::rect;

/// Width of the music modal, fixed so its columns never change share.
inline constexpr float music_panel_width = 560.0F;

/// The margin the dialog keeps from every edge of the window, so a window
/// shorter than the wanted panel clamps its list instead of pushing the footer
/// and the rows off screen.
inline constexpr float music_modal_margin = 12.0F;

/// The rows the modal's chrome is laid out from, measured from the dialog's
/// content edge.
inline constexpr float music_content_title_height = 80.0F;

inline constexpr float music_header_top = 8.0F;
inline constexpr float music_bar_header_height = 36.0F;
inline constexpr float music_head_top = 56.0F;
inline constexpr float music_head_height = 24.0F;
inline constexpr float music_list_top = 88.0F;
inline constexpr float music_list_max_height = 320.0F;
inline constexpr float music_row_height = 36.0F;
inline constexpr float music_row_pitch = 44.0F;
inline constexpr float music_row_inset = 8.0F;
inline constexpr float music_column_gap = 8.0F;
inline constexpr float music_preview_width = 78.0F;
inline constexpr float music_delete_width = 28.0F;
inline constexpr float music_global_width = 24.0F;
inline constexpr float music_empty_top = 34.0F;
inline constexpr float music_empty_height = 26.0F;
inline constexpr float music_footer_gap = 16.0F;
inline constexpr float music_button_height = 34.0F;
inline constexpr int music_head_size = 14;
inline constexpr float music_hover_speed = 8.0F;

/// The map editor's music preview as the owner of the audible track; its
/// address is the identity, so the preview only stops the track it started and
/// the music director's own background music survives the editor's teardown.
inline constexpr char music_preview_owner = 0;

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

/// The face and line color steps of one button, so the resting, hover and press
/// variants travel together instead of trading places in a long parameter list.
struct button_scheme {
    color face;
    color hover_face;
    color press_face;
    color line;
    color hover_line;
    color press_line;
    color tint;
};

/// Both complete color tiers of a mode button, bundled so the idle and engaged
/// steps can never trade places: the face glides between the tiers when the
/// engaged flag flips instead of snapping on the swap frame.
struct button_pair {
    button_scheme idle;
    button_scheme engaged;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_MAP_MUSIC_INTERNAL_TYPES_H
