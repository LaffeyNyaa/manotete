#ifndef MANOTETE_GAME_UI_DIALOG_WINDOW_TYPES_H
#define MANOTETE_GAME_UI_DIALOG_WINDOW_TYPES_H

#include "manotete/game/ui/modal_metrics.h"

namespace manotete::game::ui {
/// Size and edge clamp a centered modal panel asks for; its own type so a width
/// and a margin can never trade places at a call site.
struct dialog_shape {
    float width = 0.0F;
    float height = 0.0F;
    float margin = modal_margin;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_DIALOG_WINDOW_TYPES_H
