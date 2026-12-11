#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>

#include "manotete/inference/tts/state.h"

namespace manotete::inference::tts {
namespace {
constexpr double sinc_roll_off = 0.97;
constexpr double sinc_half_width = 24.0;
constexpr int sinc_phases = 512;

std::uint32_t read_u32(const unsigned char *data) {
    return static_cast<std::uint32_t>(data[0]) |
           (static_cast<std::uint32_t>(data[1]) << 8u) |
           (static_cast<std::uint32_t>(data[2]) << 16u) |
           (static_cast<std::uint32_t>(data[3]) << 24u);
}

std::uint16_t read_u16(const unsigned char *data) {
    return static_cast<std::uint16_t>(
        static_cast<std::uint32_t>(data[0]) |
        (static_cast<std::uint32_t>(data[1]) << 8u));
}

/** One kernel tap's filter shape: the tap's position and the cutoff it filters
    against. Both are plain doubles, so one bundled struct keeps a swapped pair
    from silently reshaping the filter. */
struct sinc_shape {
    double t = 0.0;
    double cutoff = 0.0;
};

/** t is measured in input samples from the output sample's center. */
double sinc_kernel(const sinc_shape &shape, int width) {
    if (std::fabs(shape.t) >= static_cast<double>(width)) {
        return 0.0;
    }

    const double argument =
        2.0 * 3.14159265358979323846 * shape.cutoff * shape.t;

    const double sinc =
        std::fabs(argument) < 1e-9 ? 1.0 : std::sin(argument) / argument;

    const double x = shape.t / static_cast<double>(width);

    const double window = 0.42 + 0.5 * std::cos(3.14159265358979323846 * x) +
                          0.08 * std::cos(2.0 * 3.14159265358979323846 * x);

    return sinc * window;
}

/** The two sample rates a resample runs between. One bundled pair so an
    in/out swap cannot quietly reverse the conversion. */
struct rate_pair {
    int in = 0;
    int out = 0;
};

/** Phase-quantized polyphase sinc; decimation or linear interpolation would
    fold the source's upper band into the 24 kHz voice print. */
void resample_signal(const std::int16_t *samples16, int raw_count,
                     const rate_pair &rates, float *out, int out_count) {
    const double step =
        static_cast<double>(rates.in) / static_cast<double>(rates.out);

    const double cutoff = sinc_roll_off * 0.5 / step;
    const int width = static_cast<int>(std::ceil(sinc_half_width * step));
    const int taps = width * 2 + 1;

    std::vector<float> table(static_cast<std::size_t>(sinc_phases) *
                             static_cast<std::size_t>(taps));

    for (int phase = 0; phase < sinc_phases; ++phase) {
        const double position =
            static_cast<double>(phase) / static_cast<double>(sinc_phases);

        float *kernel = table.data() + static_cast<std::size_t>(phase) * taps;
        double sum = 0.0;

        for (int tap = 0; tap < taps; ++tap) {
            const double t = static_cast<double>(tap - width) - position;
            kernel[tap] = static_cast<float>(sinc_kernel({t, cutoff}, width));
            sum += kernel[tap];
        }

        const float inverse = static_cast<float>(1.0 / sum);

        for (int tap = 0; tap < taps; ++tap) {
            kernel[tap] *= inverse;
        }
    }

    for (int i = 0; i < out_count; ++i) {
        const double source = static_cast<double>(i) * step;
        const double base = std::floor(source);
        const double frac = source - base;

        const int phase =
            static_cast<int>(frac * static_cast<double>(sinc_phases));

        const float *kernel =
            table.data() + static_cast<std::size_t>(
                               phase < sinc_phases ? phase : sinc_phases - 1) *
                               static_cast<std::size_t>(taps);

        const int center = static_cast<int>(base);

        float value = 0.0f;

        for (int tap = 0; tap < taps; ++tap) {
            const int index = center - width + tap;

            if (index < 0 || index >= raw_count) {
                continue;
            }

            value +=
                kernel[tap] * (static_cast<float>(samples16[index]) / 32768.0f);
        }

        out[i] = value;
    }
}
} // namespace

int audio_load(const void *data, std::size_t size, float **out_samples,
               int *out_count) {
    const auto *bytes = static_cast<const unsigned char *>(data);
    *out_samples = nullptr;
    *out_count = 0;

    if (data == nullptr || size < 44 || std::memcmp(bytes, "RIFF", 4) != 0 ||
        std::memcmp(bytes + 8, "WAVE", 4) != 0) {
        return -1;
    }

    std::size_t offset = 12;
    std::uint16_t audio_format = 0;
    std::uint16_t channels = 0;
    std::uint32_t sample_rate = 0;
    std::uint16_t bits_per_sample = 0;
    const unsigned char *pcm_data = nullptr;
    std::size_t pcm_size = 0;

    while (offset + 8 <= size) {
        const std::uint32_t chunk_size = read_u32(bytes + offset + 4);
        const std::size_t body = offset + 8;

        if (std::memcmp(bytes + offset, "fmt ", 4) == 0 && chunk_size >= 16 &&
            chunk_size <= size - body) {
            audio_format = read_u16(bytes + body);
            channels = read_u16(bytes + body + 2);
            sample_rate = read_u32(bytes + body + 4);
            bits_per_sample = read_u16(bytes + body + 14);
        } else if (std::memcmp(bytes + offset, "data", 4) == 0) {
            pcm_data = bytes + body;
            pcm_size = chunk_size <= size - body ? chunk_size : size - body;
        }

        offset =
            body + static_cast<std::size_t>(chunk_size) + (chunk_size & 1U);
    }

    if (audio_format != 1 || channels != 1 || bits_per_sample != 16 ||
        pcm_data == nullptr || sample_rate == 0) {
        return -1;
    }

    const int raw_count = static_cast<int>(pcm_size / 2);

    if (raw_count <= 0) {
        return -1;
    }

    const auto *samples16 = reinterpret_cast<const std::int16_t *>(pcm_data);

    if (sample_rate == static_cast<std::uint32_t>(pcm_sample_rate)) {
        std::unique_ptr<float[]> samples =
            std::make_unique_for_overwrite<float[]>(
                static_cast<std::size_t>(raw_count));

        for (int i = 0; i < raw_count; ++i) {
            samples[i] = static_cast<float>(samples16[i]) / 32768.0f;
        }

        *out_samples = samples.release();
        *out_count = raw_count;
        return 0;
    }

    const int resampled_count = static_cast<int>(
        static_cast<std::int64_t>(raw_count) * pcm_sample_rate /
        static_cast<std::int64_t>(sample_rate));

    if (resampled_count <= 0) {
        return -1;
    }

    std::unique_ptr<float[]> samples = std::make_unique_for_overwrite<float[]>(
        static_cast<std::size_t>(resampled_count));

    resample_signal(samples16, raw_count,
                    {static_cast<int>(sample_rate), pcm_sample_rate},

                    samples.get(), resampled_count);

    *out_samples = samples.release();
    *out_count = resampled_count;
    return 0;
}

void audio_free(float *samples) { delete[] samples; }
} // namespace manotete::inference::tts
