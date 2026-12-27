#ifndef MANOTETE_GAME_UI_SCRIPT_EXPORT_LAYOUT_H
#define MANOTETE_GAME_UI_SCRIPT_EXPORT_LAYOUT_H

#include <array>

#include "manotete/engine/ui/theme.h"
#include "manotete/game/ui/form.h"

namespace manotete::game::ui::script_export {
/// Gap both export dialogs keep between their last content row and the footer.
inline constexpr float footer_gap = 16.0F;

/// The settings dialog is measured separately from the progress dialog because
/// it has to fit three labelled dropdown rows.
inline constexpr float settings_width = 600.0F;

inline constexpr float settings_height =
    dialog_content_top + row_gap + (3.0F * (engine::ui::row_height + row_gap)) +
    footer_gap + engine::ui::theme::modal_footer_height + dialog_padding +
    engine::ui::theme::stroke;

/// Width of the progress dialog; the settings dialog is measured separately
/// because it has to fit three labelled dropdown rows.
inline constexpr float progress_width = 520.0F;

/// The job caps its own progress just below one while the encoder still drains
/// frames, so the shares below split the bar without ever moving it backwards.
inline constexpr float rendering_complete = 0.99F;

inline constexpr float preparing_share = 0.08F;
inline constexpr float rendering_share = 0.86F;
inline constexpr float finishing_share = 0.06F;

/// The resolutions the settings dialog offers.
inline constexpr int resolution_count = 6;

inline constexpr int frame_rate_count = 3;

inline constexpr std::array<std::array<int, 2>, resolution_count> resolutions{
    {
        {640, 360},
        {854, 480},
        {1280, 720},
        {1920, 1080},
        {2560, 1440},
        {3840, 2160},
    },
};

inline constexpr std::array<int, frame_rate_count> frame_rates{{24, 30, 60}};
} // namespace manotete::game::ui::script_export

#endif // MANOTETE_GAME_UI_SCRIPT_EXPORT_LAYOUT_H
