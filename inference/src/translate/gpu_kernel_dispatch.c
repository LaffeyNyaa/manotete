#include "manotete/inference/translate/gpu_kernel_dispatch.h"

#include <stddef.h>
#include <stdint.h>

#include "manotete/inference/gpu/device.h"
#include "manotete/inference/ops/matmul.h"
#include "manotete/inference/translate/gpu_kernel_shapes.h"

static mano_status_t dispatch(mano_device_t *device, const char *name,
                              size_t name_size, uint32_t gx, uint32_t gy,
                              uint32_t gz, mano_param_block_t params,
                              const mano_binding_t *bindings,
                              size_t binding_count) {
    return mano_device_dispatch(device, name, name_size, gx, gy, gz, params,
                                bindings, binding_count);
}

mano_status_t mano_gpu_kernel_alloc_rows(mano_device_t *device, uint32_t rows,
                                         uint32_t dim,
                                         mano_buffer_id_t *out_id) {
    return mano_device_arena_alloc(device,
                                   (size_t)rows * (size_t)dim * sizeof(float),
                                   MANO_BUFFER_OWNER_TRANSLATION, out_id);
}

mano_status_t mano_gpu_kernel_gather(mano_device_t *device,
                                     const mano_gather_buffers_t *buffers,
                                     uint32_t rows, uint32_t n_embd,
                                     mano_weight_type_t token_type) {
    mano_param_block_t params = {0};

    params.rows = rows;
    params.dim = n_embd;
    params.flags = (uint32_t)token_type;

    const mano_binding_t bindings[] = {
        {1U, buffers->token_embd},
        {2U, buffers->tokens},
        {5U, buffers->out},
    };

    return dispatch(device, "gather", sizeof "gather" - 1U,
                    mano_gpu_groups(n_embd), rows, 1U, params, bindings, 3U);
}

mano_status_t mano_gpu_kernel_norm(mano_device_t *device, mano_buffer_id_t x,
                                   mano_buffer_id_t weight,
                                   mano_buffer_id_t out,
                                   const mano_norm_launch_t *shape) {
    mano_param_block_t params = {0};

    params.rows = shape->rows;
    params.dim = shape->dim;
    params.eps = shape->eps;
    params.aux0 = shape->src_off;

    const mano_binding_t bindings[] = {
        {1U, x},
        {2U, weight},
        {5U, out},
    };

    return dispatch(device, "rms_norm", sizeof "rms_norm" - 1U, shape->rows, 1U,
                    1U, params, bindings, 3U);
}

mano_status_t mano_gpu_kernel_matmul(mano_device_t *device, mano_buffer_id_t x,
                                     mano_buffer_id_t weights,
                                     mano_weight_type_t type,
                                     const mano_matmul_shape_t *shape,
                                     mano_buffer_id_t result) {
    mano_param_block_t params = {0};

    params.rows = shape->rows;
    params.dim = shape->in_dim;
    params.out = shape->out_dim;
    params.flags = (uint32_t)type;
    params.aux2 = mano_matmul_wave_rows(type, shape->out_dim);
    params.aux3 = mano_matmul_seq_tile(type, shape->out_dim, shape->rows);

    const mano_binding_t bindings[] = {
        {1U, x},
        {2U, weights},
        {5U, result},
    };

    return dispatch(device, "matmul", sizeof "matmul" - 1U,
                    mano_matmul_groups(type, shape->out_dim),
                    mano_matmul_seq_groups(type, shape->out_dim, shape->rows),
                    1U, params, bindings, 3U);
}

mano_status_t
mano_gpu_kernel_split_heads(mano_device_t *device, mano_buffer_id_t src,
                            mano_buffer_id_t dst,
                            const mano_head_geometry_t *geometry) {
    mano_param_block_t params = {0};

    params.rows = geometry->rows;
    params.dim = geometry->head_dim;
    params.out = geometry->heads;

    const mano_binding_t bindings[] = {
        {1U, src},
        {5U, dst},
    };

    return dispatch(
        device, "split_heads", sizeof "split_heads" - 1U,
        mano_gpu_groups(geometry->heads * geometry->rows * geometry->head_dim),
        1U, 1U, params, bindings, 2U);
}

mano_status_t
mano_gpu_kernel_merge_heads(mano_device_t *device, mano_buffer_id_t src,
                            mano_buffer_id_t dst,
                            const mano_head_geometry_t *geometry) {
    mano_param_block_t params = {0};

    params.rows = geometry->rows;
    params.dim = geometry->head_dim;
    params.out = geometry->heads;

    const mano_binding_t bindings[] = {
        {1U, src},
        {5U, dst},
    };

    return dispatch(
        device, "merge_heads", sizeof "merge_heads" - 1U,
        mano_gpu_groups(geometry->heads * geometry->rows * geometry->head_dim),
        1U, 1U, params, bindings, 2U);
}

mano_status_t mano_gpu_kernel_rope(mano_device_t *device, mano_buffer_id_t x,
                                   mano_buffer_id_t positions,
                                   const mano_head_geometry_t *geometry,
                                   float theta_scale) {
    mano_param_block_t params = {0};

    params.rows = geometry->rows;
    params.dim = geometry->head_dim;
    params.out = geometry->heads;
    params.scale = theta_scale;

    const mano_binding_t bindings[] = {
        {1U, x},
        {2U, positions},
    };

    return dispatch(device, "rope_1d", sizeof "rope_1d" - 1U,
                    mano_gpu_groups(geometry->head_dim / 2U), geometry->rows,
                    geometry->heads, params, bindings, 2U);
}

mano_status_t
mano_gpu_kernel_elementwise(mano_device_t *device, const char *name,
                            size_t name_size, mano_buffer_id_t a,
                            mano_buffer_id_t b,
                            const mano_elementwise_write_t *target) {
    mano_param_block_t params = {0};

    params.rows = target->count;

    const mano_binding_t bindings[] = {
        {1U, a},
        {2U, b},
        {5U, target->out},
    };

    return dispatch(device, name, name_size, mano_gpu_groups(target->count), 1U,
                    1U, params, bindings, 3U);
}
