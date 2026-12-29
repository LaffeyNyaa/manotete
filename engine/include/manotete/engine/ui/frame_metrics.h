#ifndef MANO_ENGINE_UI_FRAME_METRICS_H
#define MANO_ENGINE_UI_FRAME_METRICS_H

#include "manotete/engine/ui/frame_metrics_types.h"
#include "manotete/engine/ui/rect.h"

/// Geometry and timing shared by every widget in one frame. The handle is
/// opaque; `mano_frame_t` owns it and every widget reads it through
/// that frame.
typedef struct mano_frame_metrics mano_frame_metrics_t;

/// @return A metrics object at scale 1 with a zero viewport, or NULL when it
/// cannot be allocated.
mano_frame_metrics_t *mano_frame_metrics_create(void);

/// Releases `metrics`; NULL is a no-op.
void mano_frame_metrics_destroy(mano_frame_metrics_t *metrics);

/// Publishes the window extent and frame delta, and derives the dp viewport
/// covering the whole window: the toolkit adds no edge margin and reads no
/// system safe area, so every screen fills the surface.
/// @param metrics Metrics to fill.
/// @param values Window size, scale and frame time of this frame.
void mano_frame_metrics_reset(mano_frame_metrics_t *metrics,
                              mano_metrics_values_t values);

/// @return How many device pixels one dp covers.
float mano_frame_metrics_scale(const mano_frame_metrics_t *metrics);

/// @return Seconds since the previous frame, already clamped by the context.
float mano_frame_metrics_dt(const mano_frame_metrics_t *metrics);

/// @return The window width in dp.
int mano_frame_metrics_dp_width(const mano_frame_metrics_t *metrics);

/// @return The window height in dp.
int mano_frame_metrics_dp_height(const mano_frame_metrics_t *metrics);

/// @return The window width in device pixels.
int mano_frame_metrics_pixel_width(const mano_frame_metrics_t *metrics);

/// @return The window height in device pixels.
int mano_frame_metrics_pixel_height(const mano_frame_metrics_t *metrics);

/// @return The whole window as a rectangle in dp, which is also the default
/// clip of the draw list.
mano_rect_t mano_frame_metrics_viewport(const mano_frame_metrics_t *metrics);

#endif // MANO_ENGINE_UI_FRAME_METRICS_H
