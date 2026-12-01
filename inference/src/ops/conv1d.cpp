#include "mano/inference/ops/conv1d.h"

#include <cstddef>
#include <cstdint>

#include "mano/inference/ops/quant.h"

#include "mano/inference/ops/tensor_state.h"

constexpr int conv_block_floats = 16384;

namespace mano::inference::ops {

namespace {

int conv_row_block(int row_elems) {
    int rows = conv_block_floats / row_elems;

    if (rows < 1) {
        rows = 1;
    }

    return rows;
}

/** Returns everything the call drew from the arena, including on error paths.
 */
class scratch_guard {
  public:
    explicit scratch_guard(arena &memory)
        : memory_(memory), mark_(memory.used()) {}

    scratch_guard(const scratch_guard &) = delete;
    scratch_guard &operator=(const scratch_guard &) = delete;

    ~scratch_guard() { memory_.rewind(mark_); }

  private:
    arena &memory_;
    std::size_t mark_;
};

} // namespace

std::size_t conv1d_workspace_size(weight_type type, int in_channels, int kernel,
                                  int groups) {
    (void)type;

    if (in_channels <= 0 || kernel <= 0 || groups <= 0 ||
        in_channels % groups != 0) {
        return 0;
    }

    const std::uint64_t row_elems =
        static_cast<std::uint64_t>(in_channels / groups) *
        static_cast<std::uint64_t>(kernel);

    return static_cast<std::size_t>(
               conv_row_block(static_cast<int>(row_elems)) * row_elems) *
           sizeof(float);
}

int conv1d(const float *x, const void *weights, const float *bias,
           weight_type type, int t_in, int in_channels, int out_channels,
           int kernel, int stride, int dilation, int padding, int groups,
           float *out, arena &arena) {
    const scratch_guard guard(arena);

    if (x == nullptr || weights == nullptr || out == nullptr || t_in <= 0 ||
        in_channels <= 0 || out_channels <= 0 || kernel <= 0 || stride <= 0 ||
        dilation <= 0 || padding < 0 || groups <= 0 ||
        in_channels % groups != 0 || out_channels % groups != 0 ||
        static_cast<unsigned>(type) > static_cast<unsigned>(weight_type::Q6K)) {
        return -1;
    }

    const std::int64_t span = static_cast<std::int64_t>(dilation) *
                              static_cast<std::int64_t>(kernel - 1);

    const std::int64_t t_out64 =
        (static_cast<std::int64_t>(t_in) +
         2 * static_cast<std::int64_t>(padding) - span - 1) /
            static_cast<std::int64_t>(stride) +
        1;

    if (t_out64 <= 0) {
        return -1;
    }

    const int t_out = static_cast<int>(t_out64);

    const int in_g = in_channels / groups;
    const int out_g = out_channels / groups;

    const std::uint64_t row_elems =
        static_cast<std::uint64_t>(in_g) * static_cast<std::uint64_t>(kernel);

    const int rows = conv_row_block(static_cast<int>(row_elems));

    if (type == weight_type::F16) {
        float *xr = static_cast<float *>(
            arena.alloc(static_cast<std::size_t>(t_in) *
                        static_cast<std::size_t>(in_channels) * sizeof(float)));

        if (xr == nullptr) {
            return -2;
        }

        const std::size_t count = static_cast<std::size_t>(t_in) *
                                  static_cast<std::size_t>(in_channels);

        for (std::size_t i = 0; i < count; ++i) {
            xr[i] = fp16_to_fp32(fp32_to_fp16(x[i]));
        }

        x = xr;
    }

    float *ws = static_cast<float *>(arena.alloc(
        static_cast<std::size_t>(rows * row_elems) * sizeof(float)));

    if (ws == nullptr) {
        return -2;
    }

    for (int g = 0; g < groups; ++g) {
        for (int o0 = 0; o0 < out_g; o0 += rows) {
            const int rc = rows < out_g - o0 ? rows : out_g - o0;

            if (weight_dequant_rows(weights, type, row_elems,
                                    static_cast<std::uint64_t>(g * out_g + o0),
                                    static_cast<std::uint64_t>(rc), ws) != 0) {
                return -1;
            }

            for (int r = 0; r < rc; ++r) {
                const int o = g * out_g + o0 + r;

                const float *wrow =
                    ws + static_cast<std::size_t>(r) * row_elems;

                for (int t = 0; t < t_out; ++t) {
                    float acc = 0.0f;
                    const int base = t * stride - padding;

                    for (int i = 0; i < in_g; ++i) {
                        const float *wk =
                            wrow + static_cast<std::size_t>(i) * kernel;

                        const int c = g * in_g + i;

                        for (int k = 0; k < kernel; ++k) {
                            const int idx = base + k * dilation;

                            if (idx < 0 || idx >= t_in) {
                                continue;
                            }

                            acc +=
                                wk[k] *
                                x[static_cast<std::size_t>(idx) * in_channels +
                                  c];
                        }
                    }

                    out[static_cast<std::size_t>(t) * out_channels + o] =
                        bias != nullptr ? acc + bias[o] : acc;
                }
            }
        }
    }

    return 0;
}

} // namespace mano::inference::ops
