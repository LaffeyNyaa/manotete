#include "manotete/engine/media/resampler.h"

#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

// Kernel half-length in input samples per quality level; the spread spans
// quality 0-10 from coarse to fine, with the default (4) at 17.
static const size_t RESAMPLER_HALF_LENGTH[MANO_RESAMPLER_QUALITY_MAX + 1U] = {
    2U, 3U, 5U, 9U, 17U, 25U, 41U, 65U, 97U, 145U, 193U};

// Hard cap on the downsample-scaled half-length; voice rates stay far below
// it, and it bounds the per-output cost for extreme rate pairs.
#define RESAMPLER_HALF_LENGTH_LIMIT 4096U

// Passband edge as a fraction of the output Nyquist rate; slightly below 1 so
// the transition band stays inside the window.
#define RESAMPLER_CUTOFF 0.95

#define RESAMPLER_PI 3.14159265358979323846

struct mano_resampler {
    size_t channels;
    int rate;
    int target_rate;
    double cutoff; // Kernel cutoff in input-sample units, at most 1.
    double beta;   // Kaiser window shape parameter.
    size_t half;   // Kernel half-length in input samples.
    // Interleaved history of the most recent input frames; indices before
    // buffer_start and after the input stream read as silence.
    float *buffer;
    size_t buffer_capacity; // Frames the buffer can hold.
    size_t buffer_frames;
    size_t buffer_start; // Absolute frame index of buffer[0].
    size_t frames_in;    // Absolute frame index past the appended input.
    size_t out_count;    // Absolute frame index of the next output.
};

// Modified Bessel function of the first kind, order zero, by power series;
// converges quickly for the Kaiser betas used here.
static double kaiser_i0(double x) {
    double term = 1.0;
    double sum = 1.0;
    for (int k = 1; k < 32; ++k) {
        term *= (x * x) / (4.0 * (double)(k * k));
        sum += term;
        if (term < 1.0e-12 * sum) {
            break;
        }
    }
    return sum;
}

static double sinc(double x) {
    if (fabs(x) < 1.0e-9) {
        return 1.0;
    }
    return sin(RESAMPLER_PI * x) / (RESAMPLER_PI * x);
}

// Returns true when `frames` more interleaved frames fit after growing the
// history buffer; the buffer only ever grows with one conversion's usage.
static bool history_reserve(mano_resampler_t *state, size_t frames) {
    const size_t channels = state->channels;
    const size_t needed = (state->buffer_frames + frames) * channels;

    if (needed <= state->buffer_capacity * channels) {
        return true;
    }

    size_t capacity = state->buffer_capacity * channels;
    if (capacity == 0U) {
        capacity = 1024U * channels;
    }

    while (capacity < needed) {
        if (capacity > SIZE_MAX / 2U) {
            return false;
        }
        capacity *= 2U;
    }

    if (capacity > SIZE_MAX / sizeof(float)) {
        return false;
    }

    float *grown = realloc(state->buffer, capacity * sizeof(float));
    if (grown == NULL) {
        return false;
    }

    state->buffer = grown;
    state->buffer_capacity = capacity / channels;
    return true;
}

// @return Borrowed frame `index`, or NULL when it lies outside the history;
// the caller reads NULL as silence.
static const float *history_frame(const mano_resampler_t *state,
                                  long long index) {
    const size_t offset = (size_t)index - state->buffer_start;
    if (index < 0 || (long long)state->buffer_start > index ||
        offset >= state->buffer_frames) {
        return NULL;
    }
    return state->buffer + (offset * state->channels);
}

// Evaluates one output frame from the windowed sinc kernel centred on
// `position`, an exact rational input-sample coordinate. The kernel is
// normalized by its own sum, which keeps the DC gain at unity for every phase
// and cutoff.
static void produce_frame(mano_resampler_t *state, double position,
                          float *out) {
    const size_t channels = state->channels;
    const double half = (double)state->half;
    const long long center = (long long)floor(position);
    const double beta = state->beta;
    const double i0_beta = kaiser_i0(beta);

    double sum = 0.0;
    double acc[8] = {0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0};

    for (long long i = center - (long long)state->half;
         i <= center + (long long)state->half; ++i) {
        const double t = position - (double)i;
        if (fabs(t) >= half) {
            continue;
        }

        const double u = t / half;
        const double window = kaiser_i0(beta * sqrt(1.0 - u * u)) / i0_beta;
        const double weight = state->cutoff * sinc(state->cutoff * t) * window;

        sum += weight;

        const float *frame = history_frame(state, i);
        if (frame == NULL) {
            continue;
        }

        for (size_t c = 0U; c < channels; ++c) {
            acc[c] += weight * (double)frame[c];
        }
    }

    if (sum <= 0.0) {
        sum = 1.0;
    }

    for (size_t c = 0U; c < channels; ++c) {
        out[c] = (float)(acc[c] / sum);
    }
}

// Drops history frames no future output can reach, keeping the buffer small
// across a whole clip.
static void history_trim(mano_resampler_t *state) {
    const double next = (double)state->out_count * (double)state->rate /
                        (double)state->target_rate;
    long long keep = (long long)floor(next) - (long long)state->half;
    if (keep < 0) {
        keep = 0;
    }

    if ((long long)state->buffer_start >= keep) {
        // Every stored frame precedes the keep point.
        state->buffer_start = state->frames_in;
        state->buffer_frames = 0U;
        return;
    }

    const size_t drop = (size_t)keep - state->buffer_start;
    if (drop == 0U || drop > state->buffer_frames) {
        return;
    }

    const size_t kept = state->buffer_frames - drop;
    if (kept > 0U) {
        memmove(state->buffer, state->buffer + (drop * state->channels),
                kept * state->channels * sizeof(float));
    }
    state->buffer_start += drop;
    state->buffer_frames = kept;
}

mano_status_t mano_resampler_create(mano_resample_request_t request,
                                    int quality, mano_resampler_t **out) {
    if (out == NULL || request.channels == 0U || request.channels > 8U ||
        request.rate <= 0 || request.target_rate <= 0) {
        return MANO_ERR_INVALID;
    }

    if (quality < MANO_RESAMPLER_QUALITY_MIN ||
        quality > MANO_RESAMPLER_QUALITY_MAX) {
        return MANO_ERR_INVALID;
    }

    *out = NULL;

    // Downsampling must band-limit to the output Nyquist rate; upsampling
    // keeps the input spectrum whole.
    const double ratio = (double)request.target_rate / (double)request.rate;
    const double cutoff = RESAMPLER_CUTOFF * (ratio < 1.0 ? ratio : 1.0);

    size_t half = RESAMPLER_HALF_LENGTH[quality];
    const size_t scaled = (size_t)((double)half / cutoff) + 1U;
    half = scaled > RESAMPLER_HALF_LENGTH_LIMIT ? RESAMPLER_HALF_LENGTH_LIMIT
                                                : scaled;

    mano_resampler_t *state = calloc(1U, sizeof(*state));

    if (state == NULL) {
        return MANO_ERR_ALLOC;
    }

    state->channels = request.channels;
    state->rate = request.rate;
    state->target_rate = request.target_rate;
    state->cutoff = cutoff;
    state->beta = 2.0 + (double)quality;
    state->half = half;

    *out = state;
    return MANO_OK;
}

void mano_resampler_destroy(mano_resampler_t *state) {
    if (state == NULL) {
        return;
    }

    free(state->buffer);
    free(state);
}

mano_status_t mano_resampler_run(mano_resampler_t *state, const float *input,
                                 size_t input_samples, float *output,
                                 size_t output_samples, size_t *out_written) {
    if (state == NULL || output == NULL ||
        (input == NULL && input_samples > 0U)) {
        return MANO_ERR_INVALID;
    }

    if (out_written != NULL) {
        *out_written = 0U;
    }

    if (input_samples % state->channels != 0U ||
        output_samples % state->channels != 0U) {
        return MANO_ERR_INVALID;
    }

    const size_t channels = state->channels;
    const bool draining = input == NULL;

    if (!draining && input_samples > 0U) {
        const size_t frames = input_samples / channels;

        if (!history_reserve(state, frames)) {
            return MANO_ERR_ALLOC;
        }

        if (state->buffer_frames == 0U) {
            state->buffer_start = state->frames_in;
        }

        const size_t offset = state->buffer_frames * channels;

        for (size_t i = 0U; i < input_samples; ++i) {
            state->buffer[offset + i] = input[i];
        }

        state->buffer_frames += frames;
        state->frames_in += frames;
    }

    const size_t out_frames = output_samples / channels;
    const size_t history_end = state->buffer_start + state->buffer_frames;
    size_t written = 0U;

    while (written < out_frames) {
        const double position = (double)state->out_count * (double)state->rate /
                                (double)state->target_rate;

        if (draining) {
            // Past the input plus the kernel tail there is nothing left to
            // interpolate, so silence would only repeat.
            if (position > (double)state->frames_in + (double)state->half) {
                break;
            }
        } else if ((double)state->out_count * (double)state->rate /
                           (double)state->target_rate +
                       (double)state->half >=
                   (double)history_end) {
            // The kernel window reaches past the fed input; wait for more.
            break;
        }

        produce_frame(state, position, output + (written * channels));
        ++written;
        ++state->out_count;
    }

    history_trim(state);

    if (out_written != NULL) {
        *out_written = written * channels;
    }

    return MANO_OK;
}
