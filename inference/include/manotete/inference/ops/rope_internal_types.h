#ifndef MANOTETE_INFERENCE_OPS_ROPE_INTERNAL_TYPES_H
#define MANOTETE_INFERENCE_OPS_ROPE_INTERNAL_TYPES_H

namespace manotete::inference::ops {
struct rope_shape {
    int n_head;
    int seq;
    int head_dim;
};
} // namespace manotete::inference::ops

#endif // MANOTETE_INFERENCE_OPS_ROPE_INTERNAL_TYPES_H
