#ifndef MANOTETE_GAME_UI_FADE_H
#define MANOTETE_GAME_UI_FADE_H

#include <algorithm>
#include <cmath>

namespace manotete::game::ui {
/** Linear opacity approach every screen uses to fade a view in and out. */
struct fade {
    float current = 0.0F;
    float target = 0.0F;
    float speed = 6.0F;

    [[nodiscard]] bool settled() const { return current == target; }

    /** Pins the reveal target from whether the view is wanted, so a call site
        declares only its open flag instead of rewriting `? 1.0F : 0.0F`. */
    void sync(bool open) { target = open ? 1.0F : 0.0F; }

    /** The clamped alpha the view paints with this frame. */
    [[nodiscard]] float alpha() const {
        return std::clamp(current, 0.0F, 1.0F);
    }

    /** Whether anything is still on screen, open or fading out, so a panel that
        keeps its text through the fade-out is still drawn. */
    [[nodiscard]] bool visible() const { return current > 0.0F; }

    /** Whether the view is wanted or still on screen, so a dialog may keep its
        captured title and body until it has fully faded away. */
    [[nodiscard]] bool alive() const { return target > 0.0F || current > 0.0F; }

    /** Whether the view is fully revealed and staying, so it may take input; a
        view already closing has lost its target even while still opaque. */
    [[nodiscard]] bool revealed() const {
        return current >= 1.0F && target >= 1.0F;
    }

    /** Whether a closed view has fully faded out, so its snapshot text may be
        released without shrinking a panel that is still visible. */
    [[nodiscard]] bool released() const {
        return target <= 0.0F && current <= 0.0F;
    }

    /** Snaps the view shut, dropping both its opacity and its target so the
        next opening fades in from black instead of resuming a stale reveal. */
    void reset() {
        current = 0.0F;
        target = 0.0F;
    }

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
