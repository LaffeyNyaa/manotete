#ifndef MANO_ENGINE_UI_CONTEXT_H
#define MANO_ENGINE_UI_CONTEXT_H

#include <stdbool.h>
#include <stdint.h>

#include <SDL3/SDL.h>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/splash_screen_types.h"
#include "manotete/engine/ui/types.h"

/// Hosts the hand-written user interface on top of the shared GPU renderer: it
/// owns the frame input state, the glyph atlas and the draw list of the screen
/// that is currently shown. The handle is opaque and owned by the application.
typedef struct mano_context mano_context_t;

/// Creates a context on `target`; the renderer must outlive it.
/// @param target Renderer the UI draws through.
/// @return The context, or NULL when the text engine or the white texture
/// cannot be created or a container cannot be allocated.
mano_context_t *mano_context_create(mano_renderer_t *target);

/// Releases `context`, its white texture and every sub-object it owns; NULL is
/// a no-op.
void mano_context_destroy(mano_context_t *context);

/// Queues one platform event for the next frame.
void mano_context_handle_event(mano_context_t *context, const SDL_Event *event);

/// Starts a frame: converts the pointer to dp, resets the per-frame input and
/// prepares the draw list.
/// @param logical Window extent in dp.
/// @param pixels Back-buffer extent in pixels; a zero side falls back to
/// `logical`.
/// @param delta_time Seconds since the previous frame, clamped by the context.
void mano_context_begin_frame(mano_context_t *context, mano_dp_extent_t logical,
                              mano_pixel_extent_t pixels, float delta_time);

/// Finishes the frame: runs the queued popups, sweeps the focus, paints the
/// cover, runs the readouts and syncs the platform text input.
void mano_context_end_frame(mano_context_t *context);

/// Submits everything recorded this frame to the renderer.
void mano_context_render(mano_context_t *context);

/// @return The state every widget and screen draws into.
mano_frame_t *mano_context_frame(mano_context_t *context);

/// Drops every widget state and the cached finger capture, as a screen switch
/// does.
void mano_context_clear_widgets(mano_context_t *context);

/// @return How many device pixels one dp covers.
float mano_context_scale(const mano_context_t *context);

/// @return The window width in dp.
int mano_context_width(const mano_context_t *context);

/// @return The window height in dp.
int mano_context_height(const mano_context_t *context);

/// Drops the text layout cache, for example after a language change.
void mano_context_reset_text_cache(mano_context_t *context);

/// Sets the opacity of the screen cover; zero stops it blocking input.
void mano_context_set_cover(mano_context_t *context, float alpha);

/// @return Opacity of the screen cover.
float mano_context_cover(const mano_context_t *context);

/// Draws the single startup loading screen and presents it: the title follows
/// `phase` without a fade in between, `progress` is the combined fraction of
/// both stages so the bar never restarts at the switch, and `done` starts the
/// one fade-out.
/// @return True while the screen still has to stay up.
bool mano_context_splash_frame(mano_context_t *context,
                               mano_dp_extent_t logical,
                               mano_pixel_extent_t pixels,
                               mano_splash_phase_t phase, float progress,
                               bool done);

/// Compatibility form for callers that still pass the logical and pixel extents
/// as loose ints; forwards to the bundled form.
bool mano_context_splash_frame_loose(mano_context_t *context, int width,
                                     int height, int pixel_width,
                                     int pixel_height,
                                     mano_splash_phase_t phase, float progress,
                                     bool done);

/// Bakes the glyphs the loading screen prints, so it never bakes on demand.
void mano_context_begin_splash_text(mano_context_t *context);

/// Starts baking every other glyph the interface can print in the background.
void mano_context_begin_font_prebake(mano_context_t *context);

/// Packs finished glyphs into the atlas within the given budget, for a caller
/// that is still on the loading screen.
void mano_context_advance_font_prebake(mano_context_t *context,
                                       uint64_t budget_microseconds);

/// @return Fraction of queued glyphs already packed, in [0, 1].
float mano_context_font_prebake_progress(const mano_context_t *context);

/// @return True while the background glyph queue still has work.
bool mano_context_font_prebake_pending(const mano_context_t *context);

/// @return True when the queue was served entirely from the disk cache;
/// meaningful only right after `begin_font_prebake`.
bool mano_context_font_prebake_cached(const mano_context_t *context);

/// Leaves the cover opaque for the first game screen to fade in from.
void mano_context_finish_splash(mano_context_t *context);

#endif // MANO_ENGINE_UI_CONTEXT_H
