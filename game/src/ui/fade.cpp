#include "manotete/game/ui/fade.h"

#include <algorithm>
#include <cmath>

namespace manotete::game::ui {
bool fade::settled() const { return current == target; }

void fade::sync(bool open) { target = open ? 1.0F : 0.0F; }

float fade::alpha() const { return std::clamp(current, 0.0F, 1.0F); }

bool fade::visible() const { return current > 0.0F; }

bool fade::alive() const { return target > 0.0F || current > 0.0F; }

bool fade::revealed() const { return current >= 1.0F && target >= 1.0F; }

bool fade::released() const { return target <= 0.0F && current <= 0.0F; }

void fade::reset() {
    current = 0.0F;
    target = 0.0F;
}

void fade::advance(float delta) {
    const float step = speed * delta;

    if (std::fabs(target - current) <= step) {
        current = target;
    } else {
        current += target > current ? step : -step;
    }
}
} // namespace manotete::game::ui
