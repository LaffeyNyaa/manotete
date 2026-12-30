#ifndef MANO_ENGINE_CORE_SCALAR_H
#define MANO_ENGINE_CORE_SCALAR_H

/// @return `value` clamped to [low, high].
float mano_scalar_clamp_float(float value, float low, float high);

/// @return `value` clamped to [low, high].
int mano_scalar_clamp_int(int value, int low, int high);

/// @return `value` clamped to [0, 1].
float mano_scalar_clamp_unit(float value);

/// @return The larger of `left` and `right`.
float mano_scalar_max_float(float left, float right);

#endif // MANO_ENGINE_CORE_SCALAR_H
