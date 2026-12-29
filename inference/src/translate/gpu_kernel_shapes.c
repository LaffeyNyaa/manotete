#include "manotete/inference/translate/gpu_kernel_shapes.h"

#include <stddef.h>
#include <stdint.h>

#include "manotete/inference/translate/gpu_pipeline_types.h"

uint32_t mano_gpu_groups(uint32_t count) { return (count + 63U) / 64U; }

size_t mano_gpu_kv_cache_bytes(const mano_model_view_t *model) {
    return (size_t)model->n_kv_head * (size_t)model->head_dim *
           (size_t)model->context_size * sizeof(float);
}
