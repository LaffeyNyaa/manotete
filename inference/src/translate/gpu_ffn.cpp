#include <cstddef>
#include <cstdint>

#include "manotete/inference/gpu/device.h"
#include "manotete/inference/translate/gpu_pipeline_internal.h"

namespace manotete::inference::translate {
/// The feed-forward half of a layer, whose delta lands on the carried
/// state.
void ffn_stage(gpu::device &device, const model_view &model, pass_state &pass,
               const layer_state &gpu_layer, std::uint32_t rows) {
    const std::uint32_t n_embd = model.n_embd;
    const std::uint32_t n_ff = model.n_ff;
    const std::uint32_t seq = rows;

    const std::size_t x_bytes =
        static_cast<std::size_t>(rows) * n_embd * sizeof(float);

    const gpu::buffer_id normed_ffn =
        device.arena_alloc(x_bytes, gpu::buffer_owner::Translation);

    norm(device, pass.x.at(pass.x_current), gpu_layer.ffn_norm, normed_ffn,
         norm_launch{
             .rows = seq,
             .dim = n_embd,
             .eps = model.rms_eps,
             .src_off = 0U,
         });

    const std::size_t ffn_bytes =
        static_cast<std::size_t>(rows) * n_ff * sizeof(float);

    const gpu::buffer_id gate =
        device.arena_alloc(ffn_bytes, gpu::buffer_owner::Translation);

    const gpu::buffer_id up =
        device.arena_alloc(ffn_bytes, gpu::buffer_owner::Translation);

    const gpu::buffer_id hidden_buf =
        device.arena_alloc(ffn_bytes, gpu::buffer_owner::Translation);

    const gpu::buffer_id ffn_delta =
        device.arena_alloc(x_bytes, gpu::buffer_owner::Translation);

    matmul(device, normed_ffn, gpu_layer.ffn_gate, gpu_layer.ffn_gate_type,
           matmul_shape{.rows = seq, .in_dim = n_embd, .out_dim = n_ff}, gate);

    matmul(device, normed_ffn, gpu_layer.ffn_up, gpu_layer.ffn_up_type,
           matmul_shape{.rows = seq, .in_dim = n_embd, .out_dim = n_ff}, up);

    swiglu(device, gate, up,
           elementwise_write{.out = hidden_buf, .count = rows * n_ff});

    matmul(device, hidden_buf, gpu_layer.ffn_down, gpu_layer.ffn_down_type,
           matmul_shape{.rows = seq, .in_dim = n_ff, .out_dim = n_embd},
           ffn_delta);

    {
        const std::uint32_t next = 1U - pass.x_current;

        const gpu::buffer_id x_next = x_slot(device, pass, next, rows, n_embd);

        add(device, pass.x.at(pass.x_current), ffn_delta,
            elementwise_write{.out = x_next, .count = rows * n_embd});

        pass.x_current = next;
    }
}
} // namespace manotete::inference::translate
