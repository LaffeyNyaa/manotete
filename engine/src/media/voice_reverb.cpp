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

struct comb_filter {
    std::vector<float> buffer;
    std::size_t cursor = 0;
    float damped = 0.0F;
};

struct allpass_filter {
    std::vector<float> buffer;
    std::size_t cursor = 0;
};

/// The two gains one comb pass mixes its delayed tap with; bundled because two
/// adjacent floats invite passing feedback as damping.
struct comb_tuning {
    float feedback = 0.0F;
    float damping = 0.0F;
};

constexpr comb_tuning wall_tuning{
    .feedback = wall_comb_feedback,
    .damping = wall_comb_damping,
};

constexpr comb_tuning indoor_tuning{
    .feedback = indoor_comb_feedback,
    .damping = indoor_comb_damping,
};

struct reverb_helpers {
    static float flush_denormal(float value) {
        return std::fabs(value) < 1.0e-15F ? 0.0F : value;
    }

    static float process_comb(comb_filter &comb, float input,
                              const comb_tuning &tuning) {
        const float delayed = comb.buffer.at(comb.cursor);

        comb.damped = flush_denormal((comb.damped * tuning.damping) +
                                     (delayed * (1.0F - tuning.damping)));

        comb.buffer.at(comb.cursor) =
            flush_denormal(input + (comb.damped * tuning.feedback));

        comb.cursor =
            comb.cursor + 1U == comb.buffer.size() ? 0U : comb.cursor + 1U;

        return delayed;
    }

    static float process_allpass(allpass_filter &allpass, float input,
                                 float feedback) {
        const float delayed = allpass.buffer.at(allpass.cursor);

        allpass.buffer.at(allpass.cursor) =
            flush_denormal(input + (delayed * feedback));

        allpass.cursor = allpass.cursor + 1U == allpass.buffer.size()
                             ? 0U
                             : allpass.cursor + 1U;

        return delayed - input;
    }
};
} // namespace

struct voice_reverb::impl {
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
        std::ranges::for_each(wall_combs, &impl::clear_comb);
        std::ranges::for_each(wall_allpasses, &impl::clear_allpass);
        std::ranges::for_each(indoor_combs, &impl::clear_comb);
        std::ranges::for_each(indoor_allpasses, &impl::clear_allpass);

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
            wet += reverb_helpers::process_comb(comb, input, wall_tuning);
        }

        wet /= static_cast<float>(wall_comb_count);

        for (allpass_filter &allpass : wall_allpasses) {
            wet = reverb_helpers::process_allpass(allpass, wet,
                                                  wall_allpass_feedback);
        }

        wall_tail = reverb_helpers::flush_denormal(
            (wall_tail * (1.0F - wall_tail_alpha)) + (wet * wall_tail_alpha));

        return wall_tail * wall_wet_gain;
    }

    float process_indoor_echo(float input) {
        const float delayed = indoor_echo_line.at(indoor_echo_cursor);

        indoor_echo_line.at(indoor_echo_cursor) =
            reverb_helpers::flush_denormal(input +
                                           (delayed * indoor_echo_feedback));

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
            wet += reverb_helpers::process_comb(comb, input, indoor_tuning);
        }

        wet /= static_cast<float>(indoor_comb_count);

        for (allpass_filter &allpass : indoor_allpasses) {
            wet = reverb_helpers::process_allpass(allpass, wet,
                                                  indoor_allpass_feedback);
        }

        return reverb_helpers::flush_denormal((echo * indoor_echo_wet_gain) +
                                              (wet * indoor_wet_gain));
    }

    static void clear_comb(comb_filter &comb) {
        std::ranges::fill(comb.buffer, 0.0F);
        comb.cursor = 0;
        comb.damped = 0.0F;
    }

    static void clear_allpass(allpass_filter &allpass) {
        std::ranges::fill(allpass.buffer, 0.0F);
        allpass.cursor = 0;
    }
};

voice_reverb::voice_reverb() : impl_(std::make_unique<impl>()) {}

voice_reverb::~voice_reverb() = default;

void voice_reverb::reset() { impl_->clear(); }

float voice_reverb::send(float sample, reverb_send mode, wall_filter &filter,
                         float wet_gain) {
    if (mode == reverb_send::Wall || mode == reverb_send::WallIndoor) {
        filter.state += wall_muffle_alpha * (sample - filter.state);
        filter.state = reverb_helpers::flush_denormal(filter.state);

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
