#ifndef MANOTETE_ENGINE_UI_FOCUS_STATE_H
#define MANOTETE_ENGINE_UI_FOCUS_STATE_H

#include <memory>

#include "manotete/engine/ui/focus_state_types.h"
#include "manotete/engine/ui/types.h"

namespace manotete::engine::ui {
/// Per-frame interaction gates, widget focus and on-screen keyboard anchor.
class focus_state {
  public:
    focus_state();
    ~focus_state();
    focus_state(const focus_state &) = delete;
    focus_state &operator=(const focus_state &) = delete;
    focus_state(focus_state &&) = delete;
    focus_state &operator=(focus_state &&) = delete;

    void set(const focus_flags &values);
    void set_interactive(bool value);
    void set_blocked(bool value);
    void set_pressed_id(widget_id value);
    void set_focus_id(widget_id value);
    void set_focus_clicked(bool value);
    void set_touch_capture(widget_id value);
    void set_text_focus(const text_focus &value);
    void clear_text_focus();

    /// Sweeps the press and focus ids after a frame's popups have run: a
    /// release clears the press id, and a press that did not click a field
    /// clears the focus id.
    void sweep_end(bool released, bool pressed);

    [[nodiscard]] focus_flags flags() const;
    [[nodiscard]] focus_ids ids() const;
    [[nodiscard]] text_focus focused_text() const;
    [[nodiscard]] bool interactive() const;
    [[nodiscard]] bool blocked() const;
    [[nodiscard]] bool focus_clicked() const;
    [[nodiscard]] widget_id pressed_id() const;
    [[nodiscard]] widget_id focus_id() const;
    [[nodiscard]] widget_id touch_capture() const;
    [[nodiscard]] widget_id text_focus_id() const;
    [[nodiscard]] rect text_focus_box() const;
    [[nodiscard]] float text_focus_cursor() const;
    [[nodiscard]] rect text_focus_caret() const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_FOCUS_STATE_H
