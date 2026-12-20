#ifndef MANOTETE_ENGINE_UI_CONTEXT_STATE_H
#define MANOTETE_ENGINE_UI_CONTEXT_STATE_H

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/scale_policy.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/touch_input.h"

namespace manotete::engine::ui {
/// Everything a context keeps between frames: the renderer and text engine it
/// draws through, the input events queued since the last frame, the layers that
/// paint in front of the screen, and the focus state the platform input method
/// is fed from. The functions below turn the queued events into frame input.
struct context_state {
    gpu::renderer *gpu = nullptr;
    text_engine text;
    draw_list draw;
    frame_state frame;
    gpu::texture_id white = gpu::texture_none;

    float scale = 1.0F;
    float delta_time = 0.0F;
    int dp_width = 0;
    int dp_height = 0;

    /// The window's own extent in dp, which the frame's viewport reports, while
    /// `dp_width` and `dp_height` give the smaller area the system never covers
    /// and that every screen lays itself out in.
    int full_dp_width = 0;

    int full_dp_height = 0;

    viewport_inset inset;
    int pixel_width = 0;
    int pixel_height = 0;

    /// The window the cached `inset` was measured for. The three window queries
    /// behind the protected inset run only when the window or its pixel size
    /// moved, or when the safe-area event marks the cache stale.
    SDL_Window *inset_window = nullptr;

    int inset_pixel_width = 0;
    int inset_pixel_height = 0;
    bool inset_dirty = true;

    point pending_mouse;
    bool pending_mouse_valid = false;
    bool pending_left_down = false;
    bool pending_left_up = false;
    bool pending_right_down = false;
    bool pending_middle_down = false;
    float pending_wheel = 0.0F;
    bool left_down = false;
    bool middle_down = false;
    std::vector<key_event> pending_keys;
    std::string pending_text;
    std::string pending_composition;
    touch_detail::state touch = {};

    /// Owns the buffers of the per-frame layers, so queueing a popup or a
    /// readout does not allocate again once the first frame has run.
    std::vector<std::function<void()>> popup_layer;

    std::vector<std::function<void()>> readout_layer;

    float cover = 0.0F;
    float splash_alpha = 0.0F;
    std::uint64_t last_tick = 0;
    std::uint64_t loading_started = 0;
    SDL_Rect text_area{};
    int text_cursor = -1;
    bool text_active = false;

    point mouse_dp = {};
    rect focus_box{};
    rect focus_caret{};
    bool focus_active = false;
    float pan = 0.0F;

    /// The widget that holds the finger, carried from the previous frame so a
    /// surface drawn before the holder still refuses the pan it lost.
    widget_id touch_capture = 0;
};

/// Records the pointer position and the button flags one mouse event leaves
/// behind.
void record_context_mouse(context_state &state, const SDL_Event &event);

/// Records the queued keystrokes, the committed text and the composition still
/// in flight for an editor.
void record_context_text(context_state &state, const SDL_Event &event);

/// Folds one finger into the touch model and mirrors the primary finger as
/// pointer state, so a single finger drives exactly one surface.
void record_context_touch(context_state &state, const SDL_Event &event);

/// Resets the frame's input fields and fills them from the events queued since
/// the last frame; the caller still starts the draw list afterwards.
void assemble_context_frame(context_state &state, touch_gesture &gestures);

/// Starts or stops the platform text input and moves its candidate rectangle to
/// the focused field, so the input method follows the caret.
void sync_context_text_input(context_state &state);
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_CONTEXT_STATE_H
