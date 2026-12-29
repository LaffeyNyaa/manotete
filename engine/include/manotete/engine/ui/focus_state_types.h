#ifndef MANO_ENGINE_UI_FOCUS_STATE_TYPES_H
#define MANO_ENGINE_UI_FOCUS_STATE_TYPES_H

#include <stdbool.h>

#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/types.h"

/// The per-frame gates every widget reads before it takes pointer input.
typedef struct mano_focus_flags {
    /// Controls drawn while false still paint but take no pointer input.
    bool interactive;

    /// A screen fade or menu keeps every control from reacting.
    bool blocked;

    bool focus_clicked;
} mano_focus_flags_t;

/// Which widget owns the press, the keyboard focus and the captured finger.
typedef struct mano_focus_ids {
    mano_widget_id_t pressed;
    mano_widget_id_t focused;

    /// The widget the finger is currently captured by: a scrollbar thumb, a
    /// seek bar, a dragged card. A scroll region that is not the owner refuses
    /// the touch pan for the frame, so a control that grabbed the finger never
    /// loses it to the page underneath.
    mano_widget_id_t touch_capture;
} mano_focus_ids_t;

/// The text field that owns the platform text input this frame; zero stops text
/// input and hides the on-screen keyboard.
typedef struct mano_text_focus {
    mano_widget_id_t id;
    mano_rect_t box;
    float cursor;

    /// Where the caret sits, so the interface lifts only as far as the
    /// on-screen keyboard needs to keep the caret visible.
    mano_rect_t caret;
} mano_text_focus_t;

#endif // MANO_ENGINE_UI_FOCUS_STATE_TYPES_H
