#ifndef MANOTETE_ENGINE_UI_BUTTON_WIDGET_H
#define MANOTETE_ENGINE_UI_BUTTON_WIDGET_H

#include <memory>
#include <string_view>

#include "manotete/engine/ui/widget_base.h"

namespace manotete::engine::ui {
/// The value range a slider thumb maps onto.
struct slider_range {
    float minimum = 0.0F;
    float maximum = 0.0F;
};

/// Buttons, checkboxes and sliders share one press animation and one face
/// colour ladder.
class button_widget : public widget_base {
  public:
    button_widget(frame &target, surface_painter &painter);
    ~button_widget() override;

    button_widget(const button_widget &) = delete;
    button_widget &operator=(const button_widget &) = delete;
    button_widget(button_widget &&) = delete;
    button_widget &operator=(button_widget &&) = delete;

    /// Draws a button and reports whether the player activated it this frame.
    /// @throws std::bad_alloc when a container grows.
    bool button(widget_id id, const rect &box, std::string_view label,
                const button_style &style = {});

    /// Draws a checkbox square in a 24x24 dp box and returns the new value;
    /// `opacity` fades it with the panel around it.
    bool checkbox(widget_id id, const rect &box, bool checked,
                  bool enabled = true, float opacity = 1.0F);

    /// Draws a slider over the given value and writes the dragged value back.
    bool slider(widget_id id, const rect &box, float &value,
                const slider_range &range);

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_BUTTON_WIDGET_H
