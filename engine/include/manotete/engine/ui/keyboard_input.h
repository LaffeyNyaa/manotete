#ifndef MANOTETE_ENGINE_UI_KEYBOARD_INPUT_H
#define MANOTETE_ENGINE_UI_KEYBOARD_INPUT_H

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "manotete/engine/ui/widget_common.h"

namespace manotete::engine::ui {
/// Key presses and committed and provisional text queued for one frame.
struct keyboard_values {
    std::vector<key_event> keys;
    std::string text_input;
    std::string composition;
};

/// Per-frame keyboard events and input-method text.
class keyboard_input {
  public:
    keyboard_input();
    ~keyboard_input();
    keyboard_input(const keyboard_input &) = delete;
    keyboard_input &operator=(const keyboard_input &) = delete;
    keyboard_input(keyboard_input &&) = delete;
    keyboard_input &operator=(keyboard_input &&) = delete;

    /// Swaps in the buffers queued since the previous frame, keeping the
    /// allocations from the last frame that typed.
    void swap(keyboard_values &values);

    /// @return True for the first non-repeated press of `keycode`.
    bool consume_key(std::uint32_t keycode);

    /// Whether this frame's key events should restart the caret blink: a
    /// repeated key or a bare modifier press does not count as typing.
    [[nodiscard]] bool caret_restart() const;

    void set_keys(const std::vector<key_event> &values);
    void set_text_input(const std::string &value);
    void set_composition(const std::string &value);
    void clear_text_input();
    void clear_keys();

    [[nodiscard]] const std::vector<key_event> &keys() const;
    [[nodiscard]] const std::string &text_input() const;
    [[nodiscard]] const std::string &composition() const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_KEYBOARD_INPUT_H
