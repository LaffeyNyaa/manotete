#include "manotete/inference/ops/dequantizer.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <memory>
#include <ranges>
#include <span>

#include "manotete/inference/ops/gemm_kernel.h"
#include "manotete/inference/ops/quant.h"

namespace manotete::inference::ops {
struct dequantizer::impl {
    tensor_view output;
};

dequantizer::dequantizer(float *out)
    : impl_(std::make_unique<impl>(impl{.output = tensor_view{out, 0}})) {}

dequantizer::~dequantizer() = default;

dequantizer::dequantizer(dequantizer &&other) noexcept = default;
dequantizer &dequantizer::operator=(dequantizer &&other) noexcept = default;

int dequantizer::f32(const void *data, std::uint64_t element_count) {
    float *out = impl_->output.data();

    if (data == nullptr || out == nullptr) {
        return -1;
    }

    if (element_count > UINT64_MAX / sizeof(float)) {
        return -1;
    }

    if (data != out) {
        std::memcpy(out, data,
                    static_cast<std::size_t>(element_count) * sizeof(float));
    }

    return 0;
}

int dequantizer::f16(const void *data, std::uint64_t element_count) {
    float *out = impl_->output.data();

    if (data == nullptr || out == nullptr) {
        return -1;
    }

    const auto count = static_cast<std::size_t>(element_count);

    const std::span<const std::uint8_t> source{
        static_cast<const std::uint8_t *>(data), count * sizeof(std::uint16_t)};

    const std::span<float> result{out, count};
    auto in = source.begin();

    for (float &value : result) {
        std::uint16_t bits = 0;
        std::memcpy(&bits, &*in, sizeof(bits));
        in += 2;
        value = fp16_to_fp32(bits);
    }

    return 0;
}

int dequantizer::q4_k(const void *blocks, std::uint64_t element_count) {
    float *out = impl_->output.data();

    if (blocks == nullptr || out == nullptr ||
        element_count % quant_group_size != 0) {
        return -1;
    }

    const auto count = static_cast<std::size_t>(element_count);

    const std::span<const std::uint8_t> source{
        static_cast<const std::uint8_t *>(blocks),
        static_cast<std::size_t>(element_count / quant_group_size) *
            sizeof(q4_k_block)};

    const std::span<float> result{out, count};
    auto block_cursor = source.begin();
    auto out_cursor = result.begin();

    for (std::uint64_t i = 0; i != element_count / quant_group_size; ++i) {
        q4_k_block block{};
        std::memcpy(&block, &*block_cursor, sizeof(block));
        block_cursor += sizeof(q4_k_block);

        const std::span<const std::uint8_t> q{block.qs};

        const float d = fp16_to_fp32(block.d);
        const float min = fp16_to_fp32(block.dmin);

        int is = 0;
        std::uint8_t sc = 0;
        std::uint8_t m = 0;

        for (int j = 0; j < quant_group_size; j += 64) {
            quant_scale_min_k4(is + 0, block.scales.data(),
                               k4_scale_pair{.scale = &sc, .min = &m});

            const float d1 = d * static_cast<float>(sc);
            const float m1 = min * static_cast<float>(m);

            quant_scale_min_k4(is + 1, block.scales.data(),
                               k4_scale_pair{.scale = &sc, .min = &m});

            const float d2 = d * static_cast<float>(sc);
            const float m2 = min * static_cast<float>(m);

            const std::size_t nibbles = static_cast<std::size_t>(j / 64) * 32U;

            for (const std::uint8_t byte : q.subspan(nibbles, 32U)) {
                *out_cursor++ = (d1 * static_cast<float>(byte & 0xFU)) - m1;
            }

            for (const std::uint8_t byte : q.subspan(nibbles, 32U)) {
                *out_cursor++ = (d2 * static_cast<float>(byte >> 4U)) - m2;
            }

            is += 2;
        }
    }

    return 0;
}

int dequantizer::q6_k(const void *blocks, std::uint64_t element_count) {
    float *out = impl_->output.data();

    if (blocks == nullptr || out == nullptr ||
        element_count % quant_group_size != 0) {
        return -1;
    }

    const auto count = static_cast<std::size_t>(element_count);

    const std::span<const std::uint8_t> source{
        static_cast<const std::uint8_t *>(blocks),
        static_cast<std::size_t>(element_count / quant_group_size) *
            sizeof(q6_k_block)};

    const std::span<float> result{out, count};
    auto block_cursor = source.begin();

    for (std::uint64_t i = 0; i != element_count / quant_group_size; ++i) {
        q6_k_block block{};
        std::memcpy(&block, &*block_cursor, sizeof(block));
        block_cursor += sizeof(q6_k_block);

        const float d = fp16_to_fp32(block.d);

        const std::span<const std::uint8_t> ql{block.ql};
        const std::span<const std::uint8_t> qh{block.qh};
        const std::span<const std::int8_t> sc{block.scales};

        for (std::size_t n = 0; n != static_cast<std::size_t>(quant_group_size);
             n += 128U) {
            const std::span<const std::uint8_t> lo = ql.subspan(n / 2U, 32U);

            const std::span<const std::uint8_t> hi =
                ql.subspan((n / 2U) + 32U, 32U);

            const std::span<const std::uint8_t> nib = qh.subspan(n / 4U, 32U);
            const std::span<const std::int8_t> scales = sc.subspan(n / 16U, 8U);
            const std::span<float> o = result.subspan(n, 128U);

            auto o0 = o.begin();
            auto o1 = o.subspan(32U, 32U).begin();
            auto o2 = o.subspan(64U, 32U).begin();
            auto o3 = o.subspan(96U, 32U).begin();

            for (std::size_t l = 0; l != 32U; ++l) {
                const std::size_t is = l / 16U;

                const auto q0 =
                    static_cast<std::uint32_t>(lo.subspan(l, 1U).front());

                const auto q32 =
                    static_cast<std::uint32_t>(hi.subspan(l, 1U).front());

                const auto h =
                    static_cast<std::uint32_t>(nib.subspan(l, 1U).front());

                const std::uint32_t u1 = (q0 & 0xFU) | ((h & 3U) << 4U);

                const std::uint32_t u2 =
                    (q32 & 0xFU) | (((h >> 2U) & 3U) << 4U);

                const std::uint32_t u3 = (q0 >> 4U) | (((h >> 4U) & 3U) << 4U);

                const std::uint32_t u4 = (q32 >> 4U) | (((h >> 6U) & 3U) << 4U);

                const int q1 = static_cast<int>(u1) - 32;
                const int q2 = static_cast<int>(u2) - 32;
                const int q3 = static_cast<int>(u3) - 32;
                const int q4 = static_cast<int>(u4) - 32;

                const float c0 =
                    d * static_cast<float>(scales.subspan(is * 2U, 1U).front());

                const float c2 =
                    d * static_cast<float>(
                            scales.subspan((is * 2U) + 1U, 1U).front());

                const float c4 =
                    d * static_cast<float>(
                            scales.subspan((is * 2U) + 2U, 1U).front());

                const float c6 =
                    d * static_cast<float>(
                            scales.subspan((is * 2U) + 3U, 1U).front());

                *o0++ = c0 * static_cast<float>(q1);
                *o1++ = c2 * static_cast<float>(q2);
                *o2++ = c4 * static_cast<float>(q3);
                *o3++ = c6 * static_cast<float>(q4);
            }
        }
    }

    return 0;
}

int dequantizer::rows(const void *weights, weight_type type,
                      std::uint64_t row_elems, const row_window &rows) {
    float *dst = impl_->output.data();

    if (weights == nullptr || dst == nullptr || row_elems == 0 ||
        rows.row_count == 0) {
        return -1;
    }

    const std::uint64_t start = rows.row_begin * row_elems;
    const std::uint64_t end = start + (rows.row_count * row_elems);
    const auto count = static_cast<std::size_t>(end - start);

    switch (type) {
    case weight_type::F32: {
        const std::span<const float> source{
            std::next(static_cast<const float *>(weights),
                      static_cast<std::ptrdiff_t>(start)),
            count};

        std::memcpy(dst, source.data(), count * sizeof(float));

        return 0;
    }

    case weight_type::F16: {
        const std::span<const std::uint16_t> source{
            std::next(static_cast<const std::uint16_t *>(weights),
                      static_cast<std::ptrdiff_t>(start)),
            count};

        std::ranges::transform(source, dst, [](std::uint16_t value) {
            return fp16_to_fp32(value);
        });

        return 0;
    }
    case weight_type::Q4K:
    case weight_type::Q6K: {
        const std::size_t block_bytes = gemm_kernel::block_bytes(type);
        const std::uint64_t first_block = start / quant_group_size;
        const std::uint64_t last_block = (end - 1) / quant_group_size;
        const auto *const blocks = static_cast<const std::uint8_t *>(weights);
        std::array<float, quant_group_size> tmp{};
        dequantizer block_writer{tmp.data()};

        for (std::uint64_t b = first_block; b <= last_block; ++b) {
            const auto *const cursor =
                std::next(blocks, static_cast<std::ptrdiff_t>(b * block_bytes));

            if (type == weight_type::Q4K) {
                block_writer.q4_k(cursor, quant_group_size);
            } else {
                block_writer.q6_k(cursor, quant_group_size);
            }

            const std::uint64_t block_begin = b * quant_group_size;
            const std::uint64_t block_end = block_begin + quant_group_size;
            const std::uint64_t lo = block_begin < start ? start : block_begin;
            const std::uint64_t hi = block_end < end ? block_end : end;

            std::ranges::copy(
                std::span<const float>{tmp}.subspan(
                    static_cast<std::size_t>(lo - block_begin),
                    static_cast<std::size_t>(hi - lo)),
                std::next(dst, static_cast<std::ptrdiff_t>(lo - start)));
        }

        return 0;
    }
    default:
        return -1;
    }
}
} // namespace manotete::inference::ops
