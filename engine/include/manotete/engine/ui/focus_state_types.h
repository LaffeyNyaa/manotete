#ifndef MANOTETE_ENGINE_UI_FOCUS_STATE_TYPES_H
#define MANOTETE_ENGINE_UI_FOCUS_STATE_TYPES_H

#include "manotete/engine/ui/types.h"

namespace manotete::engine::ui {
struct focus_flags {
    /// Controls drawn while false still paint but take no pointer input.
    bool interactive = true;

    /// A screen fade or menu keeps every control from reacting.
    bool blocked = false;

    bool focus_clicked = false;
};

/// Which widget owns the press, the keyboard focus and the captured finger.
struct focus_ids {
    widget_id pressed = 0;
    widget_id focused = 0;

    /// The widget the finger is currently captured by: a scrollbar thumb, a
    /// seek bar, a dragged card. A scroll region that is not the owner refuses
    /// the touch pan for the frame, so a control that grabbed the finger never
    /// loses it to the page underneath.
    widget_id touch_capture = 0;
};

/// The text field that owns the platform text input this frame; zero stops text
/// input and hides the on-screen keyboard.
struct text_focus {
    widget_id id = 0;
    rect box;
    float cursor = 0.0F;

    /// Where the caret sits, so the interface lifts only as far as the
    /// on-screen keyboard needs to keep the caret visible.
    rect caret;
};
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_FOCUS_STATE_TYPES_H
