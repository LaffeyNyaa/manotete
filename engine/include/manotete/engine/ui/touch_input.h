#ifndef MANOTETE_ENGINE_UI_TOUCH_INPUT_H
#define MANOTETE_ENGINE_UI_TOUCH_INPUT_H

#include <array>
#include <cstddef>
#include <cstdint>

#include "manotete/engine/ui/frame.h"

namespace manotete::engine::ui::touch_detail {
inline constexpr std::size_t maximum_fingers = 5;
inline constexpr float drag_threshold = 8.0F;
inline constexpr std::uint64_t long_press_ms = 500;

struct finger {
    std::uint64_t id = 0;
    point position{};
    point start{};
    std::uint64_t started_ms = 0;
};

/// Per-frame touch gesture state of one frame window.
class state {
  public:
    std::array<finger, maximum_fingers> fingers{};
    std::size_t count = 0;
    point pan_delta{};
    float zoom_scale = 1.0F;
    point zoom_anchor{};
    float pinch_distance = 0.0F;
    bool panning = false;
    bool pinching = false;
    bool long_press_fired = false;
    bool suppress_click = false;
    bool tap_pending = false;
    bool released = false;

    void begin_frame(std::uint64_t now_ms, touch_gesture &output);
    void down(std::uint64_t id, point position, std::uint64_t now_ms);
    void move(std::uint64_t id, point position);
    void up(std::uint64_t id);
    void cancel();
};
} // namespace manotete::engine::ui::touch_detail

#endif // MANOTETE_ENGINE_UI_TOUCH_INPUT_H
