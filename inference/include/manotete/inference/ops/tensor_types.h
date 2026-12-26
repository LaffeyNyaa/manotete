#ifndef MANOTETE_INFERENCE_OPS_TENSOR_TYPES_H
#define MANOTETE_INFERENCE_OPS_TENSOR_TYPES_H

#include <cstdint>

namespace manotete::inference::ops {
enum class weight_type : std::uint8_t { F32 = 0, F16, Q4K, Q6K };

/// Packed so a fill's value and count can never be swapped at a call.
struct fill_request {
    float value;
    int count;
};

/// Bundled so add and mul can never exchange their two inputs at a call.
struct pair_inputs {
    const float *a;
    const float *b;
};

/// Packed so a swiglu call can never exchange the gate row with the up row.
struct swiglu_inputs {
    const float *gate;
    const float *up;
};

/// Bundled so a norm cannot mix extents with epsilon; both norms share it.
struct norm_shape {
    int rows;
    int dim;
    float eps;
};

/// Bundled so x and weight can never be exchanged at a call.
struct rms_norm_inputs {
    const float *x;
    const float *weight;
};

/// Bundled so x, weight and bias can never be exchanged at a call.
struct layer_norm_inputs {
    const float *x;
    const float *weight;
    const float *bias;
};

/// Bundled so extents cannot be traded; split and merge share one layout.
struct head_layout {
    int seq;
    int n_head;
    int head_dim;
};
} // namespace manotete::inference::ops

#endif // MANOTETE_INFERENCE_OPS_TENSOR_TYPES_H
