#ifndef MANOTETE_GAME_UI_SCRIPT_EXPORT_INTERNAL_TYPES_H
#define MANOTETE_GAME_UI_SCRIPT_EXPORT_INTERNAL_TYPES_H

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "manotete/engine/ui/theme.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/script_export_layout.h"

namespace manotete::game::ui::script_export {
/// The settings dialog is measured separately from the progress dialog because
/// it has to fit three labelled dropdown rows.
inline constexpr float settings_width = 600.0F;

inline constexpr float settings_height =
    dialog_content_top + row_gap + (3.0F * (engine::ui::row_height + row_gap)) +
    footer_gap + engine::ui::theme::modal_footer_height + dialog_padding +
    engine::ui::theme::stroke;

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

/// One formatted resolution list and one formatted frame rate list, kept
/// together because the settings dialog always asks for both at once.
struct export_option_labels {
    std::uint64_t key = 0;
    std::vector<std::string> resolutions;
    std::vector<std::string> frame_rates;
};
} // namespace manotete::game::ui::script_export

#endif // MANOTETE_GAME_UI_SCRIPT_EXPORT_INTERNAL_TYPES_H
