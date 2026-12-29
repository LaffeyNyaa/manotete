#ifndef MANO_INFERENCE_OPS_TENSOR_VIEW_H
#define MANO_INFERENCE_OPS_TENSOR_VIEW_H

#include <stddef.h>

#include "manotete/inference/ops/tensor_types.h"

/// A mutable float destination that borrows a caller owned buffer. Elementwise
/// and normalization kernels write through it, so the caller decides where the
/// result lands and the view never allocates.
typedef struct mano_tensor_view mano_tensor_view_t;

/// @param data Borrowed destination buffer of `count` floats.
/// @param count How many floats the destination holds.
/// @return The view, or NULL when it cannot be allocated.
mano_tensor_view_t *mano_tensor_view_create(float *data, int count);

/// Releases the view; the buffer it borrowed is left to its owner. NULL is a
/// no-op.
void mano_tensor_view_destroy(mano_tensor_view_t *view);

/// Copies `count` floats from `src`, which must not overlap the view.
void mano_tensor_view_copy(mano_tensor_view_t *view, const float *src,
                           int count);

/// Writes one value into the first `request->count` elements.
void mano_tensor_view_fill(mano_tensor_view_t *view,
                           mano_fill_request_t request);

/// out = a + b over `count` elements.
void mano_tensor_view_add(mano_tensor_view_t *view, mano_pair_inputs_t inputs,
                          int count);

/// out = a * b over `count` elements.
void mano_tensor_view_mul(mano_tensor_view_t *view, mano_pair_inputs_t inputs,
                          int count);

/// out = x * sigmoid(x) over `count` elements.
void mano_tensor_view_silu(mano_tensor_view_t *view, const float *x, int count);

/// out = 1 / (1 + exp(-x)) over `count` elements.
void mano_tensor_view_sigmoid(mano_tensor_view_t *view, const float *x,
                              int count);

/// out = silu(gate) * up over `count` elements.
void mano_tensor_view_swiglu(mano_tensor_view_t *view,
                             mano_swiglu_inputs_t inputs, int count);

/// In-place softmax over the first `count` elements.
void mano_tensor_view_softmax(mano_tensor_view_t *view, int count);

/// Root mean square normalization over `shape->rows` rows of `shape->dim`
/// elements, reading from `inputs->x` so the view and the source may differ.
void mano_tensor_view_rms_norm(mano_tensor_view_t *view,
                               mano_rms_norm_inputs_t inputs,
                               mano_norm_shape_t shape);

/// Layer normalization over `shape->rows` rows of `shape->dim` elements.
void mano_tensor_view_layer_norm(mano_tensor_view_t *view,
                                 mano_layer_norm_inputs_t inputs,
                                 mano_norm_shape_t shape);

/// Regroups [seq, n_head * head_dim] into [n_head, seq, head_dim].
void mano_tensor_view_split_heads(mano_tensor_view_t *view, const float *src,
                                  mano_head_layout_t layout);

/// Regroups [n_head, seq, head_dim] into [seq, n_head * head_dim].
void mano_tensor_view_merge_heads(mano_tensor_view_t *view, const float *src,
                                  mano_head_layout_t layout);

#endif // MANO_INFERENCE_OPS_TENSOR_VIEW_H
