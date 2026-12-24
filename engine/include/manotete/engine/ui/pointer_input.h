#ifndef MANOTETE_ENGINE_UI_POINTER_INPUT_H
#define MANOTETE_ENGINE_UI_POINTER_INPUT_H

#include <memory>

#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"

namespace manotete::engine::ui {
/// Button transitions of one frame, bundled so a flag can never land in
/// another flag's slot.
struct mouse_flags {
    bool down = false;
    bool pressed = false;
    bool released = false;
    bool right_pressed = false;
    bool middle_pressed = false;
    bool middle_down = false;
};

struct wheel_state {
    float step = 0.0F;
    bool used = false;
};

/// Everything the pointer and touch contribute to one frame.
struct pointer_values {
    point mouse{};
    mouse_flags buttons;
    wheel_state wheel;
    touch_gesture touch;
};

/// Per-frame pointer, wheel and touch input, plus the scrolling areas claimed
/// by popups and focused text editors.
class pointer_input {
  public:
    pointer_input();
    ~pointer_input();
    pointer_input(const pointer_input &) = delete;
    pointer_input &operator=(const pointer_input &) = delete;
    pointer_input(pointer_input &&) = delete;
    pointer_input &operator=(pointer_input &&) = delete;

    void set(const pointer_values &values);
    void set_mouse(const point &value);
    void set_buttons(const mouse_flags &value);
    void set_wheel(const wheel_state &value);
    void set_wheel_used(bool value);
    void set_touch(const touch_gesture &value);
    void set_popup_wheel_area(const rect &value);
    void set_text_scroll_area(const rect &value);
    void clear_areas();

    /// Suppresses the one-finger pan for this frame while a drag owns the
    /// finger, so an enclosing scroll region does not pan underneath it.
    void clear_pan();

    [[nodiscard]] point mouse() const;
    [[nodiscard]] mouse_flags buttons() const;
    [[nodiscard]] wheel_state wheel() const;
    [[nodiscard]] touch_gesture touch() const;
    [[nodiscard]] rect popup_wheel_area() const;
    [[nodiscard]] rect text_scroll_area() const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_POINTER_INPUT_H
