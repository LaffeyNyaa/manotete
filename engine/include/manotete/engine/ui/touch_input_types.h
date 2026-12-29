#ifndef MANO_ENGINE_UI_TOUCH_INPUT_TYPES_H
#define MANO_ENGINE_UI_TOUCH_INPUT_TYPES_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/ui/rect.h"

/// One finger the touch state tracks: its stable id, where it is now, where it
/// went down and when, so a drag threshold and a long press can be measured
/// against its own start rather than against the previous frame.
typedef struct mano_finger {
    uint64_t id;
    mano_point_t position;
    mano_point_t start;
    uint64_t started_ms;
} mano_finger_t;

/// The fingers a touch sequence holds, packed at the front so the two lowest
/// are the ones a pinch is derived from. Active entries are always the first
/// `count`, which is what lets a removal pull the rest forward.
typedef struct mano_finger_set {
    mano_finger_t items[5];
    size_t count;
} mano_finger_set_t;

#endif // MANO_ENGINE_UI_TOUCH_INPUT_TYPES_H
