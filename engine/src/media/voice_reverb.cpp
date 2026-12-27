#include "manotete/engine/media/voice_reverb.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <memory>
#include <ranges>
#include <vector>

namespace manotete::engine::media {
namespace {
/// The two gains one comb pass mixes its delayed tap with; bundled because two
/// adjacent floats invite passing feedback as damping.
struct comb_tuning {
    float feedback = 0.0F;
    float damping = 0.0F;
};

constexpr std::size_t wall_comb_count = 4;
constexpr std::size_t wall_allpass_count = 2;
constexpr std::size_t indoor_comb_count = 3;
constexpr std::size_t indoor_allpass_count = 1;

constexpr float wall_muffle_alpha = 0.16F;
constexpr float wall_comb_feedback = 0.81F;
constexpr float wall_comb_damping = 0.40F;
constexpr float wall_comb_input_scale = 1.0F - wall_comb_feedback;
constexpr float wall_allpass_feedback = 0.5F;
constexpr float wall_tail_alpha = 0.45F;
constexpr float wall_wet_gain = 0.35F;

constexpr float indoor_comb_feedback = 0.52F;
constexpr float indoor_comb_damping = 0.15F;
constexpr float indoor_comb_input_scale = 1.0F - indoor_comb_feedback;
constexpr float indoor_allpass_feedback = 0.5F;
constexpr float indoor_wet_gain = 0.38F;

/// 70 ms at 48 kHz: a discrete reflection spaced far enough to stay audible
/// where the diffuse indoor body alone would vanish into the dry voice.
constexpr std::size_t indoor_echo_delay = 3360U;

constexpr float indoor_echo_feedback = 0.35F;
constexpr float indoor_echo_wet_gain = 0.55F;

constexpr std::array<std::size_t, wall_comb_count> wall_comb_delays{
    1409,
    1523,
    1663,
    1777,
};

constexpr std::array<std::size_t, wall_allpass_count> wall_allpass_delays{
    239,
    83,
};

constexpr std::array<std::size_t, indoor_comb_count> indoor_comb_delays{
    863,
    983,
    1103,
};

constexpr std::array<std::size_t, indoor_allpass_count> indoor_allpass_delays{
    179,
};

constexpr comb_tuning wall_tuning{
    .feedback = wall_comb_feedback,
    .damping = wall_comb_damping,
};

constexpr comb_tuning indoor_tuning{
    .feedback = indoor_comb_feedback,
    .damping = indoor_comb_damping,
};

/// Keeps a decaying tail from settling into denormals, which cost far more
/// than the flush on every architecture the mixer runs on.
float flush_denormal(float value) {
    return std::fabs(value) < 1.0e-15F ? 0.0F : value;
}
} // namespace

struct voice_reverb::impl {
    /// One comb tap of a unit: a delay line read back through a one-pole
    /// low-pass, so each reflection darkens as it decays.
    struct comb_filter {
        std::vector<float> buffer;
        std::size_t cursor = 0;
        float damped = 0.0F;

        /// Mixes `input` into the delay line and returns the delayed tap.
        float process(float input, const comb_tuning &tuning);

        void clear();
    };

    /// One allpass tap of a unit, which returns its delayed sample minus the
    /// incoming one so the reflections keep their energy while they smear.
    struct allpass_filter {
        std::vector<float> buffer;
        std::size_t cursor = 0;

        /// Mixes `input` into the delay line and returns the allpass tap.
        float process(float input, float feedback);

        void clear();
    };

    std::array<comb_filter, wall_comb_count> wall_combs;
    std::array<allpass_filter, wall_allpass_count> wall_allpasses;
    std::array<comb_filter, indoor_comb_count> indoor_combs;
    std::array<allpass_filter, indoor_allpass_count> indoor_allpasses;
    std::vector<float> indoor_echo_line;
    std::size_t indoor_echo_cursor = 0;
    float wall_input = 0.0F;
    float indoor_input = 0.0F;
    float wall_tail = 0.0F;

    impl() {
        std::ranges::transform(
            wall_comb_delays, wall_combs.begin(), [](std::size_t delay) {
                return comb_filter{.buffer = std::vector<float>(delay, 0.0F)};
            });

        std::ranges::transform(
            wall_allpass_delays, wall_allpasses.begin(), [](std::size_t delay) {
                return allpass_filter{
                    .buffer = std::vector<float>(delay, 0.0F),
                };
            });

        std::ranges::transform(
            indoor_comb_delays, indoor_combs.begin(), [](std::size_t delay) {
                return comb_filter{.buffer = std::vector<float>(delay, 0.0F)};
            });

        std::ranges::transform(indoor_allpass_delays, indoor_allpasses.begin(),
                               [](std::size_t delay) {
                                   return allpass_filter{
                                       .buffer =
                                           std::vector<float>(delay, 0.0F),
                                   };
                               });

        indoor_echo_line.assign(indoor_echo_delay, 0.0F);
    }

    void clear() {
        std::ranges::for_each(wall_combs, &comb_filter::clear);
        std::ranges::for_each(wall_allpasses, &allpass_filter::clear);
        std::ranges::for_each(indoor_combs, &comb_filter::clear);
        std::ranges::for_each(indoor_allpasses, &allpass_filter::clear);

        std::ranges::fill(indoor_echo_line, 0.0F);

        indoor_echo_cursor = 0;
        wall_input = 0.0F;
        indoor_input = 0.0F;
        wall_tail = 0.0F;
    }

    float process_wall() {
        const float input = wall_input * wall_comb_input_scale;
        wall_input = 0.0F;

        float wet = 0.0F;

        for (comb_filter &comb : wall_combs) {
            wet += comb.process(input, wall_tuning);
        }

        wet /= static_cast<float>(wall_comb_count);

        for (allpass_filter &allpass : wall_allpasses) {
            wet = allpass.process(wet, wall_allpass_feedback);
        }

        wall_tail = flush_denormal((wall_tail * (1.0F - wall_tail_alpha)) +
                                   (wet * wall_tail_alpha));

        return wall_tail * wall_wet_gain;
    }

    float process_indoor_echo(float input) {
        const float delayed = indoor_echo_line.at(indoor_echo_cursor);

        indoor_echo_line.at(indoor_echo_cursor) =
            flush_denormal(input + (delayed * indoor_echo_feedback));

        indoor_echo_cursor = indoor_echo_cursor + 1U == indoor_echo_line.size()
                                 ? 0U
                                 : indoor_echo_cursor + 1U;

        return delayed;
    }

    float process_indoor() {
        const float echo = process_indoor_echo(indoor_input);
        indoor_input = 0.0F;

        const float input = echo * indoor_comb_input_scale;

        float wet = 0.0F;

        for (comb_filter &comb : indoor_combs) {
            wet += comb.process(input, indoor_tuning);
        }

        wet /= static_cast<float>(indoor_comb_count);

        for (allpass_filter &allpass : indoor_allpasses) {
            wet = allpass.process(wet, indoor_allpass_feedback);
        }

        return flush_denormal((echo * indoor_echo_wet_gain) +
                              (wet * indoor_wet_gain));
    }
};

float voice_reverb::impl::comb_filter::process(float input,
                                               const comb_tuning &tuning) {
    const float delayed = buffer.at(cursor);

    damped = flush_denormal((damped * tuning.damping) +
                            (delayed * (1.0F - tuning.damping)));

    buffer.at(cursor) = flush_denormal(input + (damped * tuning.feedback));

    cursor = cursor + 1U == buffer.size() ? 0U : cursor + 1U;

    return delayed;
}

void voice_reverb::impl::comb_filter::clear() {
    std::ranges::fill(buffer, 0.0F);
    cursor = 0;
    damped = 0.0F;
}

float voice_reverb::impl::allpass_filter::process(float input, float feedback) {
    const float delayed = buffer.at(cursor);

    buffer.at(cursor) = flush_denormal(input + (delayed * feedback));

    cursor = cursor + 1U == buffer.size() ? 0U : cursor + 1U;

    return delayed - input;
}

void voice_reverb::impl::allpass_filter::clear() {
    std::ranges::fill(buffer, 0.0F);
    cursor = 0;
}

voice_reverb::voice_reverb() : impl_(std::make_unique<impl>()) {}

voice_reverb::~voice_reverb() = default;

void voice_reverb::reset() { impl_->clear(); }

float voice_reverb::send(float sample, reverb_send mode, wall_filter &filter,
                         float wet_gain) {
    if (mode == reverb_send::Wall || mode == reverb_send::WallIndoor) {
        filter.state += wall_muffle_alpha * (sample - filter.state);
        filter.state = flush_denormal(filter.state);

        impl_->wall_input += filter.state * wet_gain;

        if (mode == reverb_send::WallIndoor) {
            impl_->indoor_input += filter.state * wet_gain;
        }

        return filter.state;
    }

    if (mode == reverb_send::Indoor) {
        impl_->indoor_input += sample * wet_gain;
        return sample;
    }

    return sample;
}

void voice_reverb::frame(const stereo_frame &stereo) {
    const float wet = impl_->process_wall() + impl_->process_indoor();
    *stereo.left += wet;
    *stereo.right += wet;
}
} // namespace manotete::engine::media
