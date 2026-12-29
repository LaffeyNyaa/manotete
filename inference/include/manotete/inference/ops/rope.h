#ifndef MANO_INFERENCE_OPS_ROPE_H
#define MANO_INFERENCE_OPS_ROPE_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/inference/ops/tensor.h"
#include "manotete/inference/status.h"

/// @param head_dim Head extent the rotation covers.
/// @return Bytes the arena must hold for one rotation call, or zero when
/// `head_dim` is not positive.
size_t mano_rope_workspace_size(int head_dim);

/// Rotates `x`, laid out as [n_head, seq, head_dim], in place by its position
/// in `positions`.
/// @param x Borrowed tensor of `n_head * seq * head_dim` floats.
/// @param positions Borrowed position of each sequence row, `seq` entries.
/// @param freq_base Base frequency of the rotation, positive.
/// @param arena Workspace for the cosine and sine table.
/// @return OK, ERR_INVALID for a NULL argument or an extent the rotation does
/// not admit, or ERR_ALLOC when the arena cannot hold the table.
mano_status_t mano_rope_1d(float *x, const int32_t *positions, int n_head,
                           int seq, int head_dim, float freq_base,
                           mano_arena_t *arena);

#endif // MANO_INFERENCE_OPS_ROPE_H
