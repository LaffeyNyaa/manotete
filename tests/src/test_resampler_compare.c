#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/media/resampler.h"
#include "manotete/tests/test_harness.h"

#ifdef MANO_HAVE_SPEEXDSP

#include <speex/speex_resampler.h>

// Linear congruential generator so both paths convert the same deterministic
// noise without pulling in a random library.
static uint32_t lcg_next(uint32_t *state) {
    *state = *state * 1664525U + 1013904223U;
    return *state;
}

static float lcg_sample(uint32_t *state) {
    return ((float)(lcg_next(state) >> 9) / 4194304.0F) - 1.0F;
}

// Converts the whole `input` with one speex state, then drains it until no
// more output appears; `output` must have room for the drain too. Speex
// counts in frames, the buffers in floats, so every length is scaled by the
// channel count.
static size_t run_speex(SpeexResamplerState *state, const float *input,
                        size_t input_samples, size_t channels, float *output,
                        size_t output_samples) {
    size_t total = 0U;

    spx_uint32_t in_len = (spx_uint32_t)(input_samples / channels);
    spx_uint32_t out_len = (spx_uint32_t)((output_samples - total) / channels);

    const int converted = speex_resampler_process_interleaved_float(
        state, input, &in_len, output, &out_len);

    if (converted != RESAMPLER_ERR_SUCCESS) {
        return 0U;
    }

    total += (size_t)out_len * channels;

    while (total < output_samples) {
        in_len = 0U;
        out_len = (spx_uint32_t)((output_samples - total) / channels);

        const int drained = speex_resampler_process_interleaved_float(
            state, NULL, &in_len, output + total, &out_len);

        if (drained != RESAMPLER_ERR_SUCCESS || out_len == 0U) {
            break;
        }

        total += (size_t)out_len * channels;
    }

    return total;
}

// Converts the whole `input` with the hand-written resampler, draining the
// filter tail after the input.
static size_t run_mano(mano_resampler_t *state, const float *input,
                       size_t input_samples, float *output,
                       size_t output_samples) {
    size_t total = 0U;

    if (MANO_OK != mano_resampler_run(state, input, input_samples, output,
                                      output_samples, &total)) {
        return 0U;
    }

    while (total < output_samples) {
        size_t written = 0U;

        if (MANO_OK != mano_resampler_run(state, NULL, 0U, output + total,
                                          output_samples - total, &written)) {
            return 0U;
        }

        if (written == 0U) {
            break;
        }

        total += written;
    }

    return total;
}

// Best alignment lag (in output samples, hand-written output shifted by it)
// and the aligned main-segment RMS difference between the two conversions.
// Both are windowed-sinc designs but with different windows, lengths and
// cutoff conventions, so their stopbands and transition bands differ; on
// broadband noise that shows up as a small broadband error. The transient at
// the start (filter spin-up) and the lag search edge are excluded, and the
// main-segment RMS must stay below 0.06 (about -24 dB): the measured values
// across the voice paths at the default quality are 0.025-0.034, so the limit
// leaves roughly twice the margin while still failing on a wrong rate pair, a
// channel mix-up or a shifted kernel.
#define COMPARE_RMS_LIMIT 0.06F

static void compare_run(size_t channels, int rate, int target_rate,
                        uint32_t seed, size_t frames, size_t skip) {
    const size_t input_samples = frames * channels;
    const size_t room =
        input_samples * (size_t)target_rate / (size_t)rate + 4096U * channels;

    float *input = malloc(input_samples * sizeof(float));
    float *speex_out = malloc(room * sizeof(float));
    float *mano_out = malloc(room * sizeof(float));
    MANO_REQUIRE(input != NULL && speex_out != NULL && mano_out != NULL);

    for (size_t i = 0U; i < input_samples; ++i) {
        input[i] = lcg_sample(&seed);
    }

    int error = RESAMPLER_ERR_SUCCESS;
    SpeexResamplerState *speex = speex_resampler_init(
        (spx_uint32_t)channels, (spx_uint32_t)rate, (spx_uint32_t)target_rate,
        SPEEX_RESAMPLER_QUALITY_DEFAULT, &error);
    MANO_REQUIRE(speex != NULL && error == RESAMPLER_ERR_SUCCESS);

    const mano_resample_request_t request = {channels, rate, target_rate};
    mano_resampler_t *mano = NULL;
    MANO_REQUIRE(MANO_OK == mano_resampler_create(request, 4, &mano));
    MANO_REQUIRE(mano != NULL);

    const size_t mano_count =
        run_mano(mano, input, input_samples, mano_out, room);

    printf("mano %d->%d ch=%zu produced=%zu\n", rate, target_rate, channels,
           mano_count / channels);
    fflush(stdout);

    const size_t speex_count =
        run_speex(speex, input, input_samples, channels, speex_out, room);

    printf("speex %d->%d ch=%zu produced=%zu\n", rate, target_rate, channels,
           speex_count / channels);
    fflush(stdout);

    const size_t expected = frames * (size_t)target_rate / (size_t)rate;
    MANO_CHECK(speex_count > 0U);
    MANO_CHECK(mano_count > 0U);
    MANO_CHECK((speex_count / channels) * 4U > expected * 3U);
    MANO_CHECK((mano_count / channels) * 4U > expected * 3U);

    // Search a lag window wide enough to cover speex's half-filter start-up
    // delay (up to about 50 output samples at the default quality), then score
    // the main segment with the best lag fixed. The first samples are excluded
    // as filter spin-up transient.
    double best_rms = 1.0e30;
    long best_lag = 0;

    for (long lag = -128; lag <= 128; ++lag) {
        double sum = 0.0;
        size_t used = 0U;

        const size_t start = skip;
        const size_t common =
            (speex_count < mano_count ? speex_count : mano_count) / channels;
        const size_t shift = (size_t)(lag > 0 ? lag : 0);

        for (size_t i = start; i + shift < common; ++i) {
            const long j = (long)i + lag;

            if (j < 0) {
                continue;
            }

            for (size_t c = 0U; c < channels; ++c) {
                const double diff = (double)mano_out[(size_t)j * channels + c] -
                                    (double)speex_out[i * channels + c];
                sum += diff * diff;
            }

            ++used;
        }

        if (used * 2U < common) {
            continue;
        }

        const double rms = sqrt(sum / (double)used);

        if (rms < best_rms) {
            best_rms = rms;
            best_lag = lag;
        }
    }

    MANO_CHECK(best_rms <= (double)COMPARE_RMS_LIMIT);
    printf("resampler %d->%d ch=%zu speex=%zu mano=%zu lag=%ld rms=%.6f\n",
           rate, target_rate, channels, speex_count / channels,
           mano_count / channels, best_lag, best_rms);

    speex_resampler_destroy(speex);
    mano_resampler_destroy(mano);
    free(input);
    free(speex_out);
    free(mano_out);
}

void mano_tests_resampler_compare(void) {
    // Voice paths: 48 kHz down to 16 kHz, 16 kHz up to 48 kHz, and the identity
    // rate for good measure.
    compare_run(1U, 48000, 16000, 0x12345678U, 4096U, 512U);
    compare_run(2U, 16000, 48000, 0x9E3779B9U, 4096U, 768U);
    compare_run(1U, 48000, 48000, 0x85EBCA6BU, 2048U, 256U);
}

#else

void mano_tests_resampler_compare(void) {
    // Without speexdsp installed there is no reference to compare against.
    printf("resampler_compare: speexdsp not available, skipped\n");
    fflush(stdout);
}

#endif
