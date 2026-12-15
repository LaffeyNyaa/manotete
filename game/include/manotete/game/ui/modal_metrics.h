#ifndef MANOTETE_GAME_UI_MODAL_METRICS_H
#define MANOTETE_GAME_UI_MODAL_METRICS_H

namespace manotete::game::ui {
/** The smallest band a centered modal keeps between its panel and every edge
    of the safe viewport, so a dialog that outgrows the window clamps to the
    screen instead of being cut off by it. */
inline constexpr float modal_margin = 16.0F;
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_MODAL_METRICS_H
