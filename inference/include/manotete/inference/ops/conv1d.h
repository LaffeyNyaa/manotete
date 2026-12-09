#pragma once

#include "manotete/inference/ops/tensor.h"

namespace manotete::inference::ops {

/**
 * Computes a 1D convolution over x laid out as [t_in, in_channels] with
 * weights of shape [out_channels, in_channels / groups, kernel]. Any scratch
 * it takes from arena is returned before it exits.
 */
int conv1d(const float *x, const void *weights, const float *bias,
           weight_type type, int t_in, int in_channels, int out_channels,
           int kernel, int stride, int dilation, int padding, int groups,
           float *out, arena &arena);

} // namespace manotete::inference::ops
