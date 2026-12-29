#ifndef MANO_INFERENCE_OPS_LINEAR_TYPES_H
#define MANO_INFERENCE_OPS_LINEAR_TYPES_H

#include <stdbool.h>

/// Sequence, input and output extents of one linear call. Bundled so a call
/// can never feed the sequence to the input extent.
typedef struct mano_linear_shape {
    int seq;
    int in_dim;
    int out_dim;
} mano_linear_shape_t;

/// Rounding applied to the activations and the weights of one linear call, so
/// the two bit-exact paths the reference GPU backend needs share one interface.
typedef struct mano_linear_options {
    bool round_input;
    bool round_weights;
} mano_linear_options_t;

#endif // MANO_INFERENCE_OPS_LINEAR_TYPES_H
