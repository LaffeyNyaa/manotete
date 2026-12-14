#ifndef MANOTETE_GAME_UI_FADE_H
#define MANOTETE_GAME_UI_FADE_H

#include <cmath>

namespace manotete::game::ui {
/** Linear opacity approach every screen uses to fade a view in and out. */
struct fade {
    float current = 0.0f;
    float target = 0.0f;
    float speed = 6.0f;

    [[nodiscard]] bool settled() const { return current == target; }

    void advance(float delta) {
        const float step = speed * delta;

        if (std::fabs(target - current) <= step) {
            current = target;
        } else {
            current += target > current ? step : -step;
        }
    }
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_FADE_H
