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
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/touch_input.h"

namespace manotete::engine::ui {
/// Everything a context keeps between frames: the renderer and text engine it
/// draws through, the input events queued since the last frame, the layers that
/// paint in front of the screen, and the focus state the platform input method
/// is fed from.
struct context_state {
    gpu::renderer *gpu = nullptr;
    text_engine text;
    draw_list draw;
    class frame frame;
    gpu::texture_id white = gpu::texture_none;

    float scale = 1.0F;
    float delta_time = 0.0F;

    /// The whole window's extent in dp, which every screen lays itself out in.
    int dp_width = 0;

    int dp_height = 0;
    int pixel_width = 0;
    int pixel_height = 0;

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
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_CONTEXT_STATE_H
