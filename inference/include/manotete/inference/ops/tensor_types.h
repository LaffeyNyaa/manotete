#ifndef MANO_INFERENCE_OPS_TENSOR_TYPES_H
#define MANO_INFERENCE_OPS_TENSOR_TYPES_H

#include <stdint.h>

/// How a weight buffer packs its elements.
typedef enum mano_weight_type {
    MANO_WEIGHT_TYPE_F32 = 0,
    MANO_WEIGHT_TYPE_F16,
    MANO_WEIGHT_TYPE_Q4_K,
    MANO_WEIGHT_TYPE_Q6_K
} mano_weight_type_t;

/// Bundled so a fill's value and count can never be swapped at a call.
typedef struct mano_fill_request {
    float value;
    int count;
} mano_fill_request_t;

/// Bundled so add and mul can never exchange their two inputs at a call.
typedef struct mano_pair_inputs {
    const float *a;
    const float *b;
} mano_pair_inputs_t;

/// Bundled so a swiglu call can never exchange the gate row with the up row.
typedef struct mano_swiglu_inputs {
    const float *gate;
    const float *up;
} mano_swiglu_inputs_t;

/// Bundled so a norm cannot mix its extents with epsilon; both norms share it.
typedef struct mano_norm_shape {
    int rows;
    int dim;
    float eps;
} mano_norm_shape_t;

/// Bundled so x and weight can never be exchanged at a call.
typedef struct mano_rms_norm_inputs {
    const float *x;
    const float *weight;
} mano_rms_norm_inputs_t;

/// Bundled so x, weight and bias can never be exchanged at a call.
typedef struct mano_layer_norm_inputs {
    const float *x;
    const float *weight;
    const float *bias;
} mano_layer_norm_inputs_t;

/// Bundled so the extents cannot be traded; split and merge share one layout.
typedef struct mano_head_layout {
    int seq;
    int n_head;
    int head_dim;
} mano_head_layout_t;

/// Bundled so a Q4_K 6-bit scale can never land in the min slot.
typedef struct mano_k4_scale_pair {
    unsigned char *scale;
    unsigned char *min;
} mano_k4_scale_pair_t;

/// Bundled so a dequantization's first row and row count cannot be exchanged.
typedef struct mano_row_window {
    uint64_t row_begin;
    uint64_t row_count;
} mano_row_window_t;

#endif // MANO_INFERENCE_OPS_TENSOR_TYPES_H
