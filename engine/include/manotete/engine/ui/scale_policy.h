#ifndef MANO_ENGINE_UI_SCALE_POLICY_H
#define MANO_ENGINE_UI_SCALE_POLICY_H

/// Reference width the UI scale is measured against.
#define MANO_REFERENCE_WIDTH 1280.0F

/// Reference height the UI scale is measured against.
#define MANO_REFERENCE_HEIGHT 720.0F

/// Smallest scale the policy ever returns.
#define MANO_SCALE_MIN 0.6F

/// The phone's smallest side is far below the reference, so a plain fit would
/// render this interface as if it were projected on a wall; the boost trades
/// the area it costs for text a player can read at arm's length, and the
/// ceiling rises with it so a tall portrait window is not capped short.
#define MANO_SCALE_BOOST 1.15F

/// Largest scale the policy ever returns.
#define MANO_SCALE_MAX 3.5F

/// Returns the UI scale a window of the given pixel size should use: how much
/// larger the UI is than it would be on the 1280x720 reference.
/// @param pixel_width Window width in device pixels.
/// @param pixel_height Window height in device pixels.
/// @return The clamped scale, or 1 for a non-positive extent.
float mano_target_ui_scale(int pixel_width, int pixel_height);

#endif // MANO_ENGINE_UI_SCALE_POLICY_H
