#ifndef MANOTETE_ENGINE_UI_FRAME_H
#define MANOTETE_ENGINE_UI_FRAME_H

#include <cstdint>
#include <memory>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/ui/focus_state.h"
#include "manotete/engine/ui/frame_metrics.h"
#include "manotete/engine/ui/keyboard_input.h"
#include "manotete/engine/ui/pointer_input.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/widget_common.h"

namespace manotete::engine::ui {
class button_widget;
class deferred_layers;
class draw_list;
class dropdown_widget;
class focus_state;
class frame_metrics;
class keyboard_input;
class layout_engine;
class pointer_input;
class scroll_widget;
class surface_painter;
class tab_strip_widget;
class text_area_widget;
class text_edit_buffer;
class text_engine;
class text_field_widget;
class widget_registry;

/// The render targets a frame draws through; only `frame::attach` and
/// `surface_painter` read the draw list and text engine directly.
struct render_targets {
    gpu::renderer *gpu = nullptr;
    draw_list *draw = nullptr;
    text_engine *text = nullptr;
};

/// Everything a frame resets from the platform input queue.
struct frame_begin {
    metrics_values metrics;
    pointer_values pointer;
    focus_flags focus;
    widget_id touch_capture = 0;
};

/// The per-frame drawing and input state every widget reads and writes. State
/// is split by responsibility into composable sub-objects.
class frame {
  public:
    frame();
    ~frame();
    frame(const frame &) = delete;
    frame &operator=(const frame &) = delete;
    frame(frame &&) = delete;
    frame &operator=(frame &&) = delete;

    /// Binds the render targets for the lifetime of the context that owns this
    /// frame, and wires the surface painter to them.
    /// @throws std::bad_alloc when a container or string grows.
    void attach(const render_targets &targets);

    /// Resets the per-frame input and scroll depth from the platform queue.
    void begin(const frame_begin &input);

    /// Whether the pointer is over an interactive area. The hit is narrowed to
    /// the draw list's active clip, so a control a scroll region has already
    /// painted past cannot answer the pointer from where it is no longer shown;
    /// with no clip in effect the whole viewport is live.
    [[nodiscard]] bool hot(const rect &area) const;

    /// Advances a hover or press animation toward its target; reports whether
    /// the value still changes.
    bool approach(float &value, const glide &goal) const;

    /// @return True for the first non-repeated press of `keycode`.
    bool consume_key(std::uint32_t keycode);

    /// Whether the pointer sits in a scrollbar's hit band of a surface that
    /// takes input this frame.
    [[nodiscard]] bool
    scrollbar_hot(const widget_detail::scroll_metrics &metrics,
                  bool enabled = true) const;

    widget_state &state(widget_id id);

    void clear_widgets();

    [[nodiscard]] surface_painter &surfaces();
    [[nodiscard]] button_widget &buttons();
    [[nodiscard]] text_field_widget &text_fields();
    [[nodiscard]] text_area_widget &text_areas();
    [[nodiscard]] scroll_widget &scrolling();
    [[nodiscard]] dropdown_widget &dropdowns();
    [[nodiscard]] tab_strip_widget &tab_strips();
    [[nodiscard]] layout_engine &layout();
    [[nodiscard]] text_edit_buffer &buffer();

    [[nodiscard]] frame_metrics &metrics();
    [[nodiscard]] pointer_input &pointer();
    [[nodiscard]] keyboard_input &keys();
    [[nodiscard]] focus_state &focus();
    [[nodiscard]] widget_registry &registry();
    [[nodiscard]] deferred_layers &deferred();

    [[nodiscard]] const surface_painter &surfaces() const;
    [[nodiscard]] const frame_metrics &metrics() const;
    [[nodiscard]] const pointer_input &pointer() const;
    [[nodiscard]] const keyboard_input &keys() const;
    [[nodiscard]] const focus_state &focus() const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_FRAME_H
