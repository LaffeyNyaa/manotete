#ifndef MANOTETE_ENGINE_UI_WIDGET_BASE_H
#define MANOTETE_ENGINE_UI_WIDGET_BASE_H

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"

namespace manotete::engine::ui {
/// Shared animation, press and pointer-edit behaviour for every widget family.
class widget_base {
  public:
    virtual ~widget_base() = 0;
    widget_base(const widget_base &) = delete;
    widget_base &operator=(const widget_base &) = delete;
    widget_base(widget_base &&) = delete;
    widget_base &operator=(widget_base &&) = delete;

    widget_base(frame &target, surface_painter &painter);

    /// Eases a control's hover share toward whether the pointer is over it, at
    /// the shared hover speed, so every hoverable surface glides alike.
    void approach_hover(widget_state &state, bool hot) const;

    /// Blends a widget's idle look into its selected or checked look by driving
    /// the widget's own glide slot and returning the eased share.
    float approach_select(widget_state &state, bool selected,
                          float speed = widget_detail::hover_speed) const;

    /// Eases the hover and drag shares a scrollbar thumb paints its color with.
    void approach_bar(widget_state &state, bool hot, bool dragging) const;

    /// Applies the hover and press animation of a control; reports whether it
    /// consumed the press started this frame. It claims the press before easing
    /// it, so a hold starts animating on the frame the pointer went down.
    bool pressable(widget_id id, const rect &box, widget_state &state,
                   bool enabled);

    /// Gives a text field the focus and the press it just took, leaving the
    /// caller to resolve the offset the pointer landed on.
    void begin_pointer_edit(widget_id id, widget_state &state);

    void release_pointer_edit(widget_id id, widget_state &state);

    /// Latches a press into a selection drag once the pointer moves away from
    /// where it went down.
    void update_drag_latch(widget_id id, widget_state &state, bool active);

    /// Advances the shared text caret fade and blink; input or a click restarts
    /// it fully visible, while an active selection holds it steady.
    float caret_opacity(widget_state &state, bool focused, bool selecting,
                        bool restart);

    /// The caret fade and the selection flag a text field paints with.
    [[nodiscard]] widget_detail::caret_paint
    caret_paint_of(widget_state &state, bool focused, bool clicked, bool typed);

    /// @return True while a mouse button or finger is down.
    [[nodiscard]] bool pointer_held() const;

    /// True when some other widget holds this finger.
    [[nodiscard]] bool finger_taken(widget_id id) const;

    [[nodiscard]] bool caret_restart() const;

    frame &frame_;
    surface_painter &painter_;
};
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_WIDGET_BASE_H
