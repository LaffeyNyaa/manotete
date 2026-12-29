#include "manotete/engine/ui/gesture_tracker.h"

#include <math.h>
#include <string.h>

float mano_gesture_distance(mano_point_t first, mano_point_t second) {
    return hypotf(first.x - second.x, first.y - second.y);
}

mano_point_t mano_gesture_midpoint(mano_point_t first, mano_point_t second) {
    const mano_point_t result = {
        (first.x + second.x) * 0.5F,
        (first.y + second.y) * 0.5F,
    };

    return result;
}

size_t mano_gesture_find_finger(const mano_finger_set_t *set, uint64_t id) {
    if (set == NULL) {
        return 0U;
    }

    for (size_t index = 0; index < set->count; ++index) {
        if (set->items[index].id == id) {
            return index;
        }
    }

    return set->count;
}

void mano_gesture_remove_finger(mano_finger_set_t *set, size_t index) {
    if (set == NULL || index >= set->count) {
        return;
    }

    // The tail is rotated left by one, so the active fingers stay packed and
    // the freed slot ends up last.
    for (size_t cursor = index; cursor + 1U < set->count; ++cursor) {
        set->items[cursor] = set->items[cursor + 1U];
    }

    --set->count;

    memset(&set->items[set->count], 0, sizeof(set->items[set->count]));
}

mano_pinch_t mano_gesture_pinch(const mano_finger_set_t *set,
                                float previous_separation) {
    mano_pinch_t pinch = {{0.0F, 0.0F}, 0.0F, 1.0F};

    if (set == NULL || set->count < 2U) {
        return pinch;
    }

    const mano_point_t first = set->items[0].position;
    const mano_point_t second = set->items[1].position;

    const float separation = mano_gesture_distance(first, second);

    pinch.anchor = mano_gesture_midpoint(first, second);
    pinch.separation = separation;

    // The first step only records its reference; folding a ratio against a zero
    // separation would divide by zero.
    if (previous_separation > 0.0F && separation > 0.0F) {
        pinch.scale = separation / previous_separation;
    }

    return pinch;
}
