#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <utility>
#include <vector>

#include "manotete/inference/cancel.h"
#include "manotete/inference/tts/state.h"

namespace manotete::inference::tts {
using ops::packed_weight;

namespace {
constexpr double m_pi = 3.14159265358979323846;
constexpr std::size_t conv_chunk_bytes = 4u << 20u;
constexpr int conv_min_frames = 16;
constexpr int dilations[3] = {2, 3, 4};

/** Real and imaginary planes of one in-place FFT; two fields so a swapped call
    cannot compile. */
struct fft_plane {
    float *re;
    float *im;
};

/** Frame count and channel count of a convolution input, bundled so a swapped
    call cannot compile. */
struct conv_input {
    int t_in;
    int in_channels;
};

/* Indices here only ever take non-negative power-of-two-derived values, so the
   bit reversal runs on same-width unsigned to keep every mask and shift plain
   unsigned arithmetic without changing any value. */
void fft_forward(fft_plane plane, int n) {
    const std::uint32_t size = static_cast<std::uint32_t>(n);

    for (std::uint32_t i = 1, j = 0; i < size; ++i) {
        std::uint32_t bit = size >> 1U;

        for (; (j & bit) != 0U; bit >>= 1U) {
            j ^= bit;
        }

        j ^= bit;

        if (i < j) {
            const float tr = plane.re[i];
            plane.re[i] = plane.re[j];
            plane.re[j] = tr;
            const float ti = plane.im[i];
            plane.im[i] = plane.im[j];
            plane.im[j] = ti;
        }
    }

    for (std::uint32_t len = 2; len <= size; len <<= 1U) {
        const std::uint32_t half = len >> 1U;

        for (std::uint32_t i = 0; i < size; i += len) {
            for (std::uint32_t k = 0; k < half; ++k) {
                const float angle = -2.0F * static_cast<float>(m_pi) *
                                    static_cast<float>(k) /
                                    static_cast<float>(len);

                const float wr = std::cos(angle);
                const float wi = std::sin(angle);
                const float xr = plane.re[i + k + half];
                const float xi = plane.im[i + k + half];
                const float vr = xr * wr - xi * wi;
                const float vi = xr * wi + xi * wr;
                const float ur = plane.re[i + k];
                const float ui = plane.im[i + k];
                plane.re[i + k] = ur + vr;
                plane.im[i + k] = ui + vi;
                plane.re[i + k + half] = ur - vr;
                plane.im[i + k + half] = ui - vi;
            }
        }
    }
}

/** Log mel frames of the voice sample; the framing has to match the reference
    encoder's or the cloned voice print drifts. */
int mel_compute(const float *samples, int sample_count,
                std::vector<float> &out_frames, int *out_count) {
    const int pad = (n_fft - hop) / 2;

    if (sample_count < pad + 1) {
        return -1;
    }

    const int padded_count = sample_count + 2 * pad;
    const int n_len = (padded_count - n_fft) / hop + 1;
    const int n_bins = n_fft / 2 + 1;
    std::vector<float> padded(static_cast<std::size_t>(padded_count));

    std::vector<float> frames(static_cast<std::size_t>(n_len) *
                              static_cast<std::size_t>(n_mel));

    std::vector<float> filter(static_cast<std::size_t>(n_mel) *
                              static_cast<std::size_t>(n_bins));

    std::vector<float> window(static_cast<std::size_t>(n_fft));
    std::vector<float> fft_re(static_cast<std::size_t>(n_fft));
    std::vector<float> fft_im(static_cast<std::size_t>(n_fft));

    for (int i = 0; i < pad; ++i) {
        padded[i] = samples[pad - i];
        padded[sample_count + pad + i] = samples[sample_count - 2 - i];
    }

    std::memcpy(padded.data() + pad, samples,
                static_cast<std::size_t>(sample_count) * sizeof(float));

    for (int i = 0; i < n_fft; ++i) {
        window[i] = 0.5F * (1.0F - std::cos(2.0F * static_cast<float>(m_pi) *
                                            static_cast<float>(i) /
                                            static_cast<float>(n_fft)));
    }

    const double min_log_hz = 1000.0;
    const double lin_slope = 3.0 / 200.0;
    const double min_log_mel = min_log_hz * lin_slope;
    const double log_step = std::log(6.4) / 27.0;
    const double fmax = 0.5 * static_cast<double>(pcm_sample_rate);
    std::array<double, n_mel + 2> hz_pts{};

    for (int i = 0; i < n_mel + 2; ++i) {
        const double m_lo = 0.0;

        const double m_hi =
            min_log_mel + std::log(fmax / min_log_hz) / log_step;

        const double m =
            m_lo + (m_hi - m_lo) * (static_cast<double>(i) / (n_mel + 1));

        hz_pts[i] = m < min_log_mel
                        ? m / lin_slope
                        : min_log_hz * std::exp((m - min_log_mel) * log_step);
    }

    const double bin_hz_step =
        static_cast<double>(pcm_sample_rate) / static_cast<double>(n_fft);

    for (int m = 0; m < n_mel; ++m) {
        const double f_left = hz_pts[m];
        const double f_center = hz_pts[m + 1];
        const double f_right = hz_pts[m + 2];

        const double denom_l =
            f_center - f_left > 1e-30 ? f_center - f_left : 1e-30;

        const double denom_r =
            f_right - f_center > 1e-30 ? f_right - f_center : 1e-30;

        const double enorm =
            2.0 / (f_right - f_left > 1e-30 ? f_right - f_left : 1e-30);

        for (int k = 0; k < n_bins; ++k) {
            const double f = static_cast<double>(k) * bin_hz_step;
            double weight = 0.0;

            if (f >= f_left && f <= f_center) {
                weight = (f - f_left) / denom_l;
            } else if (f > f_center && f <= f_right) {
                weight = (f_right - f) / denom_r;
            }

            filter[static_cast<std::size_t>(m) *
                       static_cast<std::size_t>(n_bins) +
                   static_cast<std::size_t>(k)] =
                static_cast<float>(weight * enorm);
        }
    }

    for (int t = 0; t < n_len; ++t) {
        check_cancelled();

        const float *frame = padded.data() + static_cast<std::size_t>(t) * hop;

        for (int i = 0; i < n_fft; ++i) {
            fft_re[i] = frame[i] * window[i];
            fft_im[i] = 0.0F;
        }

        fft_forward({.re = fft_re.data(), .im = fft_im.data()}, n_fft);

        for (int m = 0; m < n_mel; ++m) {
            double sum = 0.0;

            for (int k = 0; k < n_bins; ++k) {
                const float magnitude =
                    std::sqrt(fft_re[k] * fft_re[k] + fft_im[k] * fft_im[k]);

                sum += static_cast<double>(magnitude) *
                       filter[static_cast<std::size_t>(m) *
                                  static_cast<std::size_t>(n_bins) +
                              static_cast<std::size_t>(k)];
            }

            if (sum < 1e-5) {
                sum = 1e-5;
            }

            frames[static_cast<std::size_t>(t) *
                       static_cast<std::size_t>(n_mel) +
                   static_cast<std::size_t>(m)] =
                static_cast<float>(std::log(sum));
        }
    }

    out_frames = std::move(frames);
    *out_count = n_len;
    return 0;
}

/** Same padded convolution chunked through the arena, so a whole voice sample
    is never staged at once; each chunk edge copies a reflected halo. */
int conv1d_same(ops::arena &memory, const float *x, conv_input shape,
                const packed_weight &weights, int kernel, int out_channels,
                int dilation, const packed_weight &bias, float *out) {
    const int pad = ((kernel - 1) * dilation) / 2;
    const float *bias_data = static_cast<const float *>(bias.data);

    const std::size_t row_bytes =
        static_cast<std::size_t>(shape.in_channels) * sizeof(float);

    std::size_t chunk_frames = conv_chunk_bytes / row_bytes;

    if (chunk_frames < static_cast<std::size_t>(conv_min_frames)) {
        chunk_frames = static_cast<std::size_t>(conv_min_frames);
    }

    const int frames = static_cast<int>(chunk_frames);
    const std::size_t mark = memory.used();

    for (int t0 = 0; t0 < shape.t_in; t0 += frames) {
        check_cancelled();

        const int t1 = t0 + frames < shape.t_in ? t0 + frames : shape.t_in;
        const int block = t1 - t0;

        int rows = block;
        const float *src = x + static_cast<std::size_t>(t0) * shape.in_channels;

        if (pad > 0) {
            rows = block + 2 * pad;

            if (t0 >= pad && t1 + pad <= shape.t_in) {
                src =
                    x + static_cast<std::size_t>(t0 - pad) * shape.in_channels;
            } else {
                auto *buffer = static_cast<float *>(
                    memory.alloc(static_cast<std::size_t>(rows) * row_bytes));

                for (int r = 0; r < rows; ++r) {
                    int reflected = t0 - pad + r;

                    if (reflected < 0) {
                        reflected = -reflected;
                    } else if (reflected >= shape.t_in) {
                        reflected = 2 * shape.t_in - 2 - reflected;
                    }

                    if (reflected < 0) {
                        reflected = 0;
                    } else if (reflected >= shape.t_in) {
                        reflected = shape.t_in - 1;
                    }

                    std::memcpy(buffer + static_cast<std::size_t>(r) *
                                             shape.in_channels,
                                x + static_cast<std::size_t>(reflected) *
                                        shape.in_channels,
                                row_bytes);
                }

                src = buffer;
            }
        }

        const int result = ops::conv1d(
            src, weights.data, bias_data, weights.type, rows, shape.in_channels,
            out_channels, kernel, 1, dilation, 0, 1,
            out + static_cast<std::size_t>(t0) * out_channels, memory);

        memory.rewind(mark);

        if (result != 0) {
            return result;
        }
    }

    return 0;
}

int res2net(ops::arena &memory, const float *x, conv_input shape,
            const speaker_encoder_block &block, int dilation, float *out) {
    const int chunk_channels = shape.in_channels / 8;

    auto *chunk = static_cast<float *>(
        memory.alloc(static_cast<std::size_t>(shape.t_in) *
                     static_cast<std::size_t>(chunk_channels) * sizeof(float)));

    auto *prev = static_cast<float *>(
        memory.alloc(static_cast<std::size_t>(shape.t_in) *
                     static_cast<std::size_t>(chunk_channels) * sizeof(float)));

    for (int i = 0; i < 8; ++i) {
        const std::size_t offset = static_cast<std::size_t>(i) *
                                   static_cast<std::size_t>(chunk_channels);

        for (int j = 0; j < shape.t_in; ++j) {
            std::memcpy(chunk + static_cast<std::size_t>(j) *
                                    static_cast<std::size_t>(chunk_channels),
                        x +
                            static_cast<std::size_t>(j) *
                                static_cast<std::size_t>(shape.in_channels) +
                            offset,
                        static_cast<std::size_t>(chunk_channels) *
                            sizeof(float));
        }

        if (i == 0) {
            for (int j = 0; j < shape.t_in; ++j) {
                std::memcpy(
                    out +
                        static_cast<std::size_t>(j) *
                            static_cast<std::size_t>(shape.in_channels) +
                        offset,
                    chunk + static_cast<std::size_t>(j) *
                                static_cast<std::size_t>(chunk_channels),
                    static_cast<std::size_t>(chunk_channels) * sizeof(float));
            }

            continue;
        }

        if (i >= 2) {
            for (int j = 0; j < shape.t_in * chunk_channels; ++j) {
                chunk[j] += prev[j];
            }
        }

        if (conv1d_same(memory, chunk,
                        {.t_in = shape.t_in, .in_channels = chunk_channels},

                        block.res2_w[i - 1], 3, chunk_channels, dilation,
                        block.res2_b[i - 1], prev) != 0) {
            return -1;
        }

        for (int j = 0; j < shape.t_in * chunk_channels; ++j) {
            prev[j] = prev[j] > 0.0F ? prev[j] : 0.0F;
        }

        for (int j = 0; j < shape.t_in; ++j) {
            std::memcpy(out +
                            static_cast<std::size_t>(j) *
                                static_cast<std::size_t>(shape.in_channels) +
                            offset,
                        prev + static_cast<std::size_t>(j) *
                                   static_cast<std::size_t>(chunk_channels),
                        static_cast<std::size_t>(chunk_channels) *
                            sizeof(float));
        }
    }

    return 0;
}

int se_block(ops::arena &memory, float *x, conv_input shape,
             const speaker_encoder_block &block) {
    const int hidden = 128;

    auto *mean = static_cast<float *>(memory.alloc(
        static_cast<std::size_t>(shape.in_channels) * sizeof(float)));

    auto *gate = static_cast<float *>(
        memory.alloc(static_cast<std::size_t>(hidden) * sizeof(float)));

    auto *gated = static_cast<float *>(memory.alloc(
        static_cast<std::size_t>(shape.in_channels) * sizeof(float)));

    for (int c = 0; c < shape.in_channels; ++c) {
        double sum = 0.0;

        for (int i = 0; i < shape.t_in; ++i) {
            sum += x[static_cast<std::size_t>(i) *
                         static_cast<std::size_t>(shape.in_channels) +
                     static_cast<std::size_t>(c)];
        }

        mean[c] = static_cast<float>(sum / static_cast<double>(shape.t_in));
    }

    if (conv1d_same(memory, mean, {.t_in = 1, .in_channels = shape.in_channels},

                    block.se_conv1_w, 1, hidden, 1, block.se_conv1_b,
                    gate) != 0) {
        return -1;
    }

    for (int c = 0; c < hidden; ++c) {
        gate[c] = gate[c] > 0.0F ? gate[c] : 0.0F;
    }

    if (conv1d_same(memory, gate, {.t_in = 1, .in_channels = hidden},

                    block.se_conv2_w, 1, shape.in_channels, 1, block.se_conv2_b,
                    gated) != 0) {
        return -1;
    }

    ops::sigmoid(gated, shape.in_channels, gated);

    for (int i = 0; i < shape.t_in; ++i) {
        ops::mul(x + static_cast<std::size_t>(i) *
                         static_cast<std::size_t>(shape.in_channels),
                 gated, shape.in_channels,
                 x + static_cast<std::size_t>(i) *
                         static_cast<std::size_t>(shape.in_channels));
    }

    return 0;
}

int se_res2net_block(ops::arena &memory, const float *x, conv_input shape,
                     const speaker_encoder_block &block, int dilation,
                     float *out) {
    auto *h = static_cast<float *>(memory.alloc(
        static_cast<std::size_t>(shape.t_in) *
        static_cast<std::size_t>(shape.in_channels) * sizeof(float)));

    auto *h2 = static_cast<float *>(memory.alloc(
        static_cast<std::size_t>(shape.t_in) *
        static_cast<std::size_t>(shape.in_channels) * sizeof(float)));

    if (conv1d_same(memory, x, shape, block.conv_pw1_w, 1, shape.in_channels, 1,
                    block.conv_pw1_b, h) != 0) {
        return -1;
    }

    for (int i = 0; i < shape.t_in * shape.in_channels; ++i) {
        h[i] = h[i] > 0.0F ? h[i] : 0.0F;
    }

    if (res2net(memory, h, shape, block, dilation, h) != 0) {
        return -1;
    }

    if (conv1d_same(memory, h, shape, block.conv_pw2_w, 1, shape.in_channels, 1,
                    block.conv_pw2_b, h2) != 0) {
        return -1;
    }

    for (int i = 0; i < shape.t_in * shape.in_channels; ++i) {
        h2[i] = h2[i] > 0.0F ? h2[i] : 0.0F;
    }

    if (se_block(memory, h2, shape, block) != 0) {
        return -1;
    }

    ops::add(h2, x, shape.t_in * shape.in_channels, out);
    return 0;
}
} // namespace

int speaker_encoder_run(speaker_encoder &spk, ops::arena &scratch,
                        const float *samples, int sample_count,
                        float *out_embd) {
    ops::arena &memory = scratch;
    std::vector<float> mel;
    int t_len = 0;

    if (mel_compute(samples, sample_count, mel, &t_len) != 0) {
        return -1;
    }

    const float *mel_rows = mel.data();

    std::vector<float> cur(static_cast<std::size_t>(t_len) * 1536);
    std::vector<float> next(static_cast<std::size_t>(t_len) * 1536);
    std::vector<float> blocks(static_cast<std::size_t>(t_len) * 1536);

    if (conv1d_same(memory, mel_rows, {.t_in = t_len, .in_channels = n_mel},

                    spk.conv1_w, 5, 512, 1, spk.conv1_b, cur.data()) != 0) {
        return -1;
    }

    for (int i = 0; i < t_len * 512; ++i) {
        cur[i] = cur[i] > 0.0F ? cur[i] : 0.0F;
    }

    for (int b = 0; b < 3; ++b) {
        check_cancelled();
        memory.reset();

        if (se_res2net_block(memory, cur.data(),
                             {.t_in = t_len, .in_channels = 512}, spk.blocks[b],

                             dilations[b], next.data()) != 0) {
            return -1;
        }

        for (int i = 0; i < t_len; ++i) {
            std::memcpy(blocks.data() + static_cast<std::size_t>(i) * 1536 +
                            static_cast<std::size_t>(b) * 512,
                        next.data() + static_cast<std::size_t>(i) * 512,
                        512 * sizeof(float));
        }

        std::swap(cur, next);
    }

    for (int i = 0; i < t_len; ++i) {
        std::memcpy(next.data() + static_cast<std::size_t>(i) * 1536,
                    blocks.data() + static_cast<std::size_t>(i) * 1536,
                    1536 * sizeof(float));
    }

    memory.reset();

    if (conv1d_same(memory, next.data(), {.t_in = t_len, .in_channels = 1536},

                    spk.conv_out_w, 1, 1536, 1, spk.conv_out_b,
                    cur.data()) != 0) {
        return -1;
    }

    for (int i = 0; i < t_len * 1536; ++i) {
        cur[i] = cur[i] > 0.0F ? cur[i] : 0.0F;
    }

    std::vector<float> stats(3072);
    std::vector<float> attn_in(static_cast<std::size_t>(t_len) * 4608);
    std::vector<float> attn(static_cast<std::size_t>(t_len) * 1536);

    for (int c = 0; c < 1536; ++c) {
        check_cancelled();

        double mean = 0.0;

        for (int i = 0; i < t_len; ++i) {
            mean += cur[static_cast<std::size_t>(i) * 1536 +
                        static_cast<std::size_t>(c)];
        }

        mean /= static_cast<double>(t_len);
        double var = 0.0;

        for (int i = 0; i < t_len; ++i) {
            const double diff = cur[static_cast<std::size_t>(i) * 1536 +
                                    static_cast<std::size_t>(c)] -
                                mean;

            var += diff * diff;
        }

        var /= static_cast<double>(t_len);
        stats[c] = static_cast<float>(mean);
        stats[1536 + c] = static_cast<float>(std::sqrt(var + 1e-12));
    }

    for (int i = 0; i < t_len; ++i) {
        check_cancelled();

        std::memcpy(attn_in.data() + static_cast<std::size_t>(i) * 4608,
                    cur.data() + static_cast<std::size_t>(i) * 1536,
                    1536 * sizeof(float));

        for (int c = 0; c < 1536; ++c) {
            attn_in[static_cast<std::size_t>(i) * 4608 + 1536 +
                    static_cast<std::size_t>(c)] = stats[c];

            attn_in[static_cast<std::size_t>(i) * 4608 + 3072 +
                    static_cast<std::size_t>(c)] = stats[1536 + c];
        }
    }

    if (conv1d_same(memory, attn_in.data(),
                    {.t_in = t_len, .in_channels = 4608}, spk.asp_tdnn_w, 1,

                    128, 1, spk.asp_tdnn_b, attn.data()) != 0) {
        return -1;
    }

    for (int i = 0; i < t_len * 128; ++i) {
        attn[i] = attn[i] > 0.0F ? attn[i] : 0.0F;
        attn[i] = std::tanh(attn[i]);
    }

    std::vector<float> weights_t(static_cast<std::size_t>(t_len) * 1536);
    std::vector<float> col(static_cast<std::size_t>(t_len));

    if (conv1d_same(memory, attn.data(), {.t_in = t_len, .in_channels = 128},

                    spk.asp_attn_w, 1, 1536, 1, spk.asp_attn_b,
                    weights_t.data()) != 0) {
        return -1;
    }

    for (int c = 0; c < 1536; ++c) {
        check_cancelled();

        for (int i = 0; i < t_len; ++i) {
            col[i] = weights_t[static_cast<std::size_t>(i) * 1536 +
                               static_cast<std::size_t>(c)];
        }

        ops::softmax(col.data(), t_len);

        for (int i = 0; i < t_len; ++i) {
            weights_t[static_cast<std::size_t>(i) * 1536 +
                      static_cast<std::size_t>(c)] = col[i];
        }
    }

    for (int c = 0; c < 1536; ++c) {
        check_cancelled();

        double mean = 0.0;
        double var = 0.0;

        for (int i = 0; i < t_len; ++i) {
            const double weight = weights_t[static_cast<std::size_t>(i) * 1536 +
                                            static_cast<std::size_t>(c)];

            mean += weight * cur[static_cast<std::size_t>(i) * 1536 +
                                 static_cast<std::size_t>(c)];
        }

        for (int i = 0; i < t_len; ++i) {
            const double weight = weights_t[static_cast<std::size_t>(i) * 1536 +
                                            static_cast<std::size_t>(c)];

            const double diff = cur[static_cast<std::size_t>(i) * 1536 +
                                    static_cast<std::size_t>(c)] -
                                mean;

            var += weight * diff * diff;
        }

        stats[c] = static_cast<float>(mean);
        stats[1536 + c] = static_cast<float>(std::sqrt(var + 1e-12));
    }

    if (conv1d_same(memory, stats.data(), {.t_in = 1, .in_channels = 3072},

                    spk.fc_w, 1, spk_dim, 1, spk.fc_b, out_embd) != 0) {
        return -1;
    }

    memory.reset();
    return 0;
}
} // namespace manotete::inference::tts
