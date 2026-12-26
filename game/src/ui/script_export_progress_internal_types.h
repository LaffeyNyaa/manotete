#ifndef MANOTETE_GAME_UI_SCRIPT_EXPORT_PROGRESS_INTERNAL_TYPES_H
#define MANOTETE_GAME_UI_SCRIPT_EXPORT_PROGRESS_INTERNAL_TYPES_H

#include <cstdint>

#include "manotete/game/video/export_job.h"

namespace manotete::game::ui::script_export {
/// How far the export has filled the bar and how visible the bar is; one struct
/// so the two floats cannot trade places.
struct bar_fade {
    float fraction = 0.0F;
    float opacity = 0.0F;
};

/// The phase the job reports and whether it is one the dialog lingers on before
/// it fades out.
struct progress_state {
    video::export_phase phase;
    bool terminal;
};
} // namespace manotete::game::ui::script_export

#endif // MANOTETE_GAME_UI_SCRIPT_EXPORT_PROGRESS_INTERNAL_TYPES_H
