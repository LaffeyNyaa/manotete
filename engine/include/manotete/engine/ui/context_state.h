#ifndef MANO_ENGINE_UI_CONTEXT_STATE_H
#define MANO_ENGINE_UI_CONTEXT_STATE_H

#include <stdbool.h>
#include <stdint.h>

#include <SDL3/SDL.h>

#include "manotete/engine/gpu/renderer_types.h"
#include "manotete/engine/ui/deferred_layers.h"
#include "manotete/engine/ui/keyboard_input_types.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/types.h"

/// The GPU renderer the UI submits through; owned by the application.
typedef struct mano_renderer mano_renderer_t;

/// The collected triangles of one frame; owned by the UI context.
typedef struct mano_draw_list mano_draw_list_t;

/// The per-frame drawing and input state; owned by the UI context.
typedef struct mano_frame mano_frame_t;

/// The glyph atlas and layout cache that paints text; owned by the UI context.
typedef struct mano_text_engine mano_text_engine_t;

/// The per-frame touch gesture state; owned by the UI context.
typedef struct mano_touch_state mano_touch_state_t;

/// Everything a context keeps between frames: the renderer and text engine it
/// draws through, the input events queued since the last frame, the layers that
/// paint in front of the screen, and the focus state the platform input method
/// is fed from. A plain aggregate the context embeds; the handles inside it are
/// owned and released by the context.
typedef struct mano_context_state {
    mano_renderer_t *gpu;
    mano_text_engine_t *text;
    mano_draw_list_t *draw;
    mano_frame_t *frame;
    mano_texture_id_t white;

    float scale;
    float delta_time;

    /// The whole window's extent in dp, which every screen lays itself out in.
    int dp_width;

    int dp_height;
    int pixel_width;
    int pixel_height;

    mano_point_t pending_mouse;
    bool pending_mouse_valid;
    bool pending_left_down;
    bool pending_left_up;
    bool pending_right_down;
    bool pending_middle_down;
    float pending_wheel;
    bool left_down;
    bool middle_down;

    /// Key presses, committed text and composition queued since the last
    /// frame; swapped into the frame at its start so the blocks are reused.
    mano_keyboard_values_t pending_keys;

    mano_touch_state_t *touch;

    /// Owns the buffers of the per-frame layers, so queueing a popup or a
    /// readout does not allocate again once the first frame has run.
    mano_deferred_entries_t popup_layer;

    mano_deferred_entries_t readout_layer;

    float cover;
    float splash_alpha;
    uint64_t last_tick;
    uint64_t loading_started;
    SDL_Rect text_area;
    int text_cursor;
    bool text_active;

    mano_point_t mouse_dp;
    mano_rect_t focus_box;
    mano_rect_t focus_caret;
    bool focus_active;
    float pan;

    /// The widget that holds the finger, carried from the previous frame so a
    /// surface drawn before the holder still refuses the pan it lost.
    mano_widget_id_t touch_capture;
} mano_context_state_t;

#endif // MANO_ENGINE_UI_CONTEXT_STATE_H
