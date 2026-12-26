#ifndef MANOTETE_GAME_UI_SCRIPT_VOICE_PANEL_INTERNAL_TYPES_H
#define MANOTETE_GAME_UI_SCRIPT_VOICE_PANEL_INTERNAL_TYPES_H

#include <string_view>

#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"

namespace manotete::game::ui::script_edit {
inline constexpr float online_check_size = 24.0F;
inline constexpr float online_row_gap = 10.0F;

inline constexpr float online_row_height =
    online_check_size + 6.0F + engine::ui::row_height + online_row_gap;

inline constexpr float tone_label_column = 56.0F;
inline constexpr float tone_label_gap = 8.0F;
inline constexpr float tone_row_gap = 9.0F;
inline constexpr float tone_arrow_margin = 2.0F;

inline constexpr float voice_button_gap = 8.0F;

/// One generation button plus the gap below it. The measured height of the
/// block is this step times the button count, so a button added to the drawing
/// changes the scroll height through the numbers the cursor steps with.
inline constexpr float voice_button_step =
    engine::ui::row_height + voice_button_gap;

inline constexpr float voice_button_rows = 4.0F;

/// The language readout is not a full row: it is a caption line plus the
/// spacing that separates it from the tone row, kept as one band because the
/// tone row can be absent while this spacing stays.
inline constexpr float language_line_height = 22.0F;

inline constexpr float language_line_gap = 12.0F;
inline constexpr float language_section_gap = 9.0F;

inline constexpr float language_band_height =
    language_line_height + language_line_gap + language_section_gap;

/// The text sizes one online row fits its name and caption into.
struct online_row_fit {
    int label_size = 11;
    int caption_size = 11;
    float label_width = 0.0F;
    float caption_width = 0.0F;
};

/// The text size and width one online config button fits its label into.
struct button_fit {
    int size = 11;
    float width = 0.0F;
};

/// What one online row measures: its name and caption against the row width at
/// the current alpha. Bundled so the two labels and the two numbers cannot
/// trade places.
struct online_row_inputs {
    std::string_view label;
    std::string_view caption;
    float width = 0.0F;
    float alpha = 0.0F;
};

/// The widget ids of one online row, bundled so the checkbox and the config
/// button of a row can never be handed over in each other's place.
struct online_row_ids {
    engine::ui::widget_id check = 0;
    engine::ui::widget_id config = 0;
};

/// The vertical bands the voice panel stacks, in draw order. The scroll height
/// is their sum and the drawing cursor steps by these same fields, so a row the
/// panel draws is necessarily inside the region it was measured into.
struct voice_bands {
    float header = 0.0F;
    float online = 0.0F;
    float language = 0.0F;
    float tone = 0.0F;
    float buttons = 0.0F;
    float actions = 0.0F;
};
} // namespace manotete::game::ui::script_edit

#endif // MANOTETE_GAME_UI_SCRIPT_VOICE_PANEL_INTERNAL_TYPES_H
