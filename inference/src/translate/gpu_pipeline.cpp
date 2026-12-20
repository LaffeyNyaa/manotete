#include "manotete/inference/translate/gpu_pipeline.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <span>
#include <vector>

#include "manotete/inference/gpu/device.h"
#include "manotete/inference/log.h"
#include "manotete/inference/translate/gpu_pipeline_internal.h"

namespace manotete::inference::translate {
namespace {
/// A failed stage has no return slot for the cause, so the record is the only
/// place the device loss or generic failure survives.
void report_stage_failure(const gpu_state &state) {
    if (state.device != nullptr && state.device->lost()) {
        manotete::inference::log_record(manotete_log_level::Error,
                                        manotete_log_stage::DeviceLost);

        return;
    }

    manotete::inference::log_record(manotete_log_level::Error,
                                    manotete_log_stage::TranslationFailed);
}
} // namespace

int begin(gpu_state &state, const model_view &model, pass_state &pass,
          std::uint32_t rows, const std::uint32_t *tokens, std::size_t n_past) {
    if (state.device == nullptr || state.token_embd == 0) {
        return fallback;
    }

    try {
        gpu::device &device = *state.device;
        device.arena_reset(gpu::buffer_owner::Translation);
        pass = pass_state{};

        const std::size_t ids_bytes =
            static_cast<std::size_t>(rows) * sizeof(std::uint32_t);

        std::vector<std::int32_t> positions(rows);

        for (std::uint32_t t = 0; t < rows; ++t) {
            positions.at(t) = static_cast<std::int32_t>(n_past + t);
        }

        pass.positions =
            device.arena_alloc(ids_bytes, gpu::buffer_owner::Translation);

        device.buffer_upload(pass.positions,
                             std::as_bytes(std::span{positions}), 0);

        const gpu::buffer_id tokens_buf =
            device.arena_alloc(ids_bytes, gpu::buffer_owner::Translation);

        device.buffer_upload(tokens_buf, std::as_bytes(std::span{tokens, rows}),
                             0);

        pass.x.at(0) = device.arena_alloc(static_cast<std::size_t>(rows) *
                                              model.n_embd * sizeof(float),
                                          gpu::buffer_owner::Translation);

        gpu::param_block params{};
        params.rows = rows;
        params.dim = model.n_embd;
        params.flags = static_cast<std::uint32_t>(model.token_embd.type);

        const auto bindings = std::to_array<gpu::binding>({
            gpu::binding{.slot = 1, .buffer = state.token_embd},
            gpu::binding{.slot = 2, .buffer = tokens_buf},
            gpu::binding{.slot = 5, .buffer = pass.x.at(0)},
        });

        device.dispatch("gather", groups(model.n_embd), rows, 1U, params,
                        bindings);

        pass.x_on_gpu = true;
        return ok;
    } catch (...) {
        report_stage_failure(state);
        return error;
    }
}

int sync_host(gpu_state &state, const model_view &model, pass_state &pass,
              std::uint32_t rows, float *x) {
    if (!pass.x_on_gpu) {
        return ok;
    }

    try {
        gpu::device &device = *state.device;

        const std::size_t floats =
            static_cast<std::size_t>(rows) * model.n_embd;

        device.buffer_download(pass.x.at(pass.x_current),
                               std::as_writable_bytes(std::span{x, floats}), 0);
    } catch (...) {
        report_stage_failure(state);
        return error;
    }

    pass.x_on_gpu = false;
    return ok;
}

int layer(gpu_state &state, const model_view &model, pass_state &pass,
          std::uint32_t index, std::uint32_t rows, float *x) {
    if (state.device == nullptr) {
        return error;
    }

    try {
        gpu::device &device = *state.device;
        const std::uint32_t n_embd = model.n_embd;

        const std::size_t x_bytes =
            static_cast<std::size_t>(rows) * n_embd * sizeof(float);

        const layer_state &gpu_layer = state.layers.at(index);

        if (!pass.x_on_gpu) {
            if (pass.x.at(0) == 0) {
                pass.x.at(0) =
                    device.arena_alloc(x_bytes, gpu::buffer_owner::Translation);
            }

            device.buffer_upload(
                pass.x.at(0),
                std::as_writable_bytes(
                    std::span{x, static_cast<std::size_t>(rows) * n_embd}),
                0);

            pass.x_on_gpu = true;
        }

        const attention_projection projected =
            attention_project(device, model, pass, gpu_layer, rows);

        attention_mix(device, model, pass, gpu_layer,
                      mix_launch{.index = index, .rows = rows}, projected);

        ffn_stage(device, model, pass, gpu_layer, rows);

        return ok;
    } catch (...) {
        report_stage_failure(state);
        return error;
    }
}

int end(gpu_state &state, const model_view &model, pass_state &pass,
        std::uint32_t rows, float *x) {
    if (state.device == nullptr) {
        return error;
    }

    try {
        gpu::device &device = *state.device;
        const std::uint32_t n_embd = model.n_embd;
        const std::uint32_t last_row = rows - 1U;

        if (state.output == 0 || state.output_norm == 0) {
            const int sync = sync_host(state, model, pass, rows, x);
            return sync != 0 ? sync : fallback;
        }

        std::uint32_t src_off = 0U;

        if (!pass.x_on_gpu) {
            const std::size_t row_bytes =
                static_cast<std::size_t>(n_embd) * sizeof(float);

            if (pass.x.at(0) == 0) {
                pass.x.at(0) = device.arena_alloc(
                    row_bytes, gpu::buffer_owner::Translation);

                src_off = 0U;
            } else {
                src_off = last_row * n_embd;
            }

            device.buffer_upload(
                pass.x.at(0),
                std::as_writable_bytes(std::span{
                    std::next(x,
                              static_cast<std::ptrdiff_t>(
                                  static_cast<std::size_t>(last_row) * n_embd)),
                    static_cast<std::size_t>(n_embd)}),
                static_cast<std::size_t>(src_off) * sizeof(float));

            pass.x_current = 0U;
            pass.x_on_gpu = true;
        } else {
            src_off = last_row * n_embd;
        }

        const gpu::buffer_id normed =
            device.arena_alloc(static_cast<std::size_t>(n_embd) * sizeof(float),
                               gpu::buffer_owner::Translation);

        norm(device, pass.x.at(pass.x_current), state.output_norm, normed,
             norm_launch{
                 .rows = 1U,
                 .dim = n_embd,
                 .eps = model.rms_eps,
                 .src_off = src_off,
             });

        const gpu::buffer_id logits = device.arena_alloc(
            static_cast<std::size_t>(model.vocab_size) * sizeof(float),
            gpu::buffer_owner::Translation);

        matmul(device, normed, state.output, model.token_embd.type,
               matmul_shape{
                   .rows = 1U,
                   .in_dim = n_embd,
                   .out_dim = model.vocab_size,
               },
               logits);

        device.buffer_download(
            logits,
            std::as_writable_bytes(std::span{model.logits, model.vocab_size}),
            0);

        return ok;
    } catch (...) {
        report_stage_failure(state);
        return error;
    }
}
} // namespace manotete::inference::translate
