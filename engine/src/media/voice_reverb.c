#include "manotete/engine/media/voice_reverb.h"

#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/media/voice_reverb_types.h"

#define MANO_VOICE_REVERB_WALL_COMB_COUNT 4U
#define MANO_VOICE_REVERB_WALL_ALLPASS_COUNT 2U
#define MANO_VOICE_REVERB_INDOOR_COMB_COUNT 3U
#define MANO_VOICE_REVERB_INDOOR_ALLPASS_COUNT 1U

#define MANO_VOICE_REVERB_WALL_MUFFLE_ALPHA 0.16F
#define MANO_VOICE_REVERB_WALL_COMB_FEEDBACK 0.81F
#define MANO_VOICE_REVERB_WALL_COMB_DAMPING 0.40F
#define MANO_VOICE_REVERB_WALL_COMB_INPUT_SCALE                                \
    (1.0F - MANO_VOICE_REVERB_WALL_COMB_FEEDBACK)
#define MANO_VOICE_REVERB_WALL_ALLPASS_FEEDBACK 0.5F
#define MANO_VOICE_REVERB_WALL_TAIL_ALPHA 0.45F
#define MANO_VOICE_REVERB_WALL_WET_GAIN 0.35F

#define MANO_VOICE_REVERB_INDOOR_COMB_FEEDBACK 0.52F
#define MANO_VOICE_REVERB_INDOOR_COMB_DAMPING 0.15F
#define MANO_VOICE_REVERB_INDOOR_COMB_INPUT_SCALE                              \
    (1.0F - MANO_VOICE_REVERB_INDOOR_COMB_FEEDBACK)
#define MANO_VOICE_REVERB_INDOOR_ALLPASS_FEEDBACK 0.5F
#define MANO_VOICE_REVERB_INDOOR_WET_GAIN 0.38F
#define MANO_VOICE_REVERB_INDOOR_ECHO_DELAY 3360U
#define MANO_VOICE_REVERB_INDOOR_ECHO_FEEDBACK 0.35F
#define MANO_VOICE_REVERB_INDOOR_ECHO_WET_GAIN 0.55F

#define MANO_VOICE_REVERB_DENORMAL_THRESHOLD 1.0e-15F

static const size_t WALL_COMB_DELAYS[MANO_VOICE_REVERB_WALL_COMB_COUNT] = {
    1409U, 1523U, 1663U, 1777U};

static const size_t WALL_ALLPASS_DELAYS[MANO_VOICE_REVERB_WALL_ALLPASS_COUNT] =
    {239U, 83U};

static const size_t INDOOR_COMB_DELAYS[MANO_VOICE_REVERB_INDOOR_COMB_COUNT] = {
    863U, 983U, 1103U};

static const size_t
    INDOOR_ALLPASS_DELAYS[MANO_VOICE_REVERB_INDOOR_ALLPASS_COUNT] = {179U};

typedef struct reverb_comb {
    float *buffer;
    size_t size;
    size_t cursor;
    float damped;
    float feedback;
    float damping;
} reverb_comb;

typedef struct reverb_allpass {
    float *buffer;
    size_t size;
    size_t cursor;
} reverb_allpass;

struct mano_voice_reverb {
    reverb_comb wall_combs[MANO_VOICE_REVERB_WALL_COMB_COUNT];
    reverb_allpass wall_allpasses[MANO_VOICE_REVERB_WALL_ALLPASS_COUNT];
    reverb_comb indoor_combs[MANO_VOICE_REVERB_INDOOR_COMB_COUNT];
    reverb_allpass indoor_allpasses[MANO_VOICE_REVERB_INDOOR_ALLPASS_COUNT];
    float *indoor_echo_line;
    size_t indoor_echo_cursor;
    float wall_input;
    float indoor_input;
    float wall_tail;
};

static float flush_denormal(float value) {
    return fabsf(value) < MANO_VOICE_REVERB_DENORMAL_THRESHOLD ? 0.0F : value;
}

static float comb_process(reverb_comb *comb, float input) {
    const float delayed = comb->buffer[comb->cursor];

    comb->damped = flush_denormal((comb->damped * comb->damping) +
                                  (delayed * (1.0F - comb->damping)));

    comb->buffer[comb->cursor] =
        flush_denormal(input + (comb->damped * comb->feedback));

    comb->cursor = comb->cursor + 1U == comb->size ? 0U : comb->cursor + 1U;
    return delayed;
}

static void comb_clear(reverb_comb *comb) {
    memset(comb->buffer, 0, comb->size * sizeof(float));
    comb->cursor = 0U;
    comb->damped = 0.0F;
}

static float allpass_process(reverb_allpass *allpass, float input,
                             float feedback) {
    const float delayed = allpass->buffer[allpass->cursor];

    allpass->buffer[allpass->cursor] =
        flush_denormal(input + (delayed * feedback));

    allpass->cursor =
        allpass->cursor + 1U == allpass->size ? 0U : allpass->cursor + 1U;

    return delayed - input;
}

static void allpass_clear(reverb_allpass *allpass) {
    memset(allpass->buffer, 0, allpass->size * sizeof(float));
    allpass->cursor = 0U;
}

static void reverb_clear(mano_voice_reverb_t *reverb) {
    for (size_t index = 0U; index < MANO_VOICE_REVERB_WALL_COMB_COUNT;
         ++index) {
        comb_clear(&reverb->wall_combs[index]);
    }

    for (size_t index = 0U; index < MANO_VOICE_REVERB_WALL_ALLPASS_COUNT;
         ++index) {
        allpass_clear(&reverb->wall_allpasses[index]);
    }

    for (size_t index = 0U; index < MANO_VOICE_REVERB_INDOOR_COMB_COUNT;
         ++index) {
        comb_clear(&reverb->indoor_combs[index]);
    }

    for (size_t index = 0U; index < MANO_VOICE_REVERB_INDOOR_ALLPASS_COUNT;
         ++index) {
        allpass_clear(&reverb->indoor_allpasses[index]);
    }

    memset(reverb->indoor_echo_line, 0,
           MANO_VOICE_REVERB_INDOOR_ECHO_DELAY * sizeof(float));

    reverb->indoor_echo_cursor = 0U;
    reverb->wall_input = 0.0F;
    reverb->indoor_input = 0.0F;
    reverb->wall_tail = 0.0F;
}

static float process_wall(mano_voice_reverb_t *reverb) {
    const float input =
        reverb->wall_input * MANO_VOICE_REVERB_WALL_COMB_INPUT_SCALE;

    reverb->wall_input = 0.0F;

    float wet = 0.0F;

    for (size_t index = 0U; index < MANO_VOICE_REVERB_WALL_COMB_COUNT;
         ++index) {
        wet += comb_process(&reverb->wall_combs[index], input);
    }

    wet /= (float)MANO_VOICE_REVERB_WALL_COMB_COUNT;

    for (size_t index = 0U; index < MANO_VOICE_REVERB_WALL_ALLPASS_COUNT;
         ++index) {
        wet = allpass_process(&reverb->wall_allpasses[index], wet,
                              MANO_VOICE_REVERB_WALL_ALLPASS_FEEDBACK);
    }

    reverb->wall_tail = flush_denormal(
        (reverb->wall_tail * (1.0F - MANO_VOICE_REVERB_WALL_TAIL_ALPHA)) +
        (wet * MANO_VOICE_REVERB_WALL_TAIL_ALPHA));

    return reverb->wall_tail * MANO_VOICE_REVERB_WALL_WET_GAIN;
}

static float process_indoor_echo(mano_voice_reverb_t *reverb, float input) {
    const float delayed = reverb->indoor_echo_line[reverb->indoor_echo_cursor];

    reverb->indoor_echo_line[reverb->indoor_echo_cursor] = flush_denormal(
        input + (delayed * MANO_VOICE_REVERB_INDOOR_ECHO_FEEDBACK));

    reverb->indoor_echo_cursor =
        reverb->indoor_echo_cursor + 1U == MANO_VOICE_REVERB_INDOOR_ECHO_DELAY
            ? 0U
            : reverb->indoor_echo_cursor + 1U;

    return delayed;
}

static float process_indoor(mano_voice_reverb_t *reverb) {
    const float echo = process_indoor_echo(reverb, reverb->indoor_input);
    reverb->indoor_input = 0.0F;

    const float input = echo * MANO_VOICE_REVERB_INDOOR_COMB_INPUT_SCALE;

    float wet = 0.0F;

    for (size_t index = 0U; index < MANO_VOICE_REVERB_INDOOR_COMB_COUNT;
         ++index) {
        wet += comb_process(&reverb->indoor_combs[index], input);
    }

    wet /= (float)MANO_VOICE_REVERB_INDOOR_COMB_COUNT;

    for (size_t index = 0U; index < MANO_VOICE_REVERB_INDOOR_ALLPASS_COUNT;
         ++index) {
        wet = allpass_process(&reverb->indoor_allpasses[index], wet,
                              MANO_VOICE_REVERB_INDOOR_ALLPASS_FEEDBACK);
    }

    return flush_denormal((echo * MANO_VOICE_REVERB_INDOOR_ECHO_WET_GAIN) +
                          (wet * MANO_VOICE_REVERB_INDOOR_WET_GAIN));
}

static bool reverb_allocate_line(size_t count, float **out) {
    float *line = calloc(count, sizeof(float));

    if (line == NULL) {
        return false;
    }

    *out = line;
    return true;
}

static mano_status_t reverb_allocate(mano_voice_reverb_t *reverb) {
    for (size_t index = 0U; index < MANO_VOICE_REVERB_WALL_COMB_COUNT;
         ++index) {
        if (!reverb_allocate_line(WALL_COMB_DELAYS[index],
                                  &reverb->wall_combs[index].buffer)) {
            return MANO_ERR_ALLOC;
        }

        reverb->wall_combs[index].size = WALL_COMB_DELAYS[index];

        reverb->wall_combs[index].feedback =
            MANO_VOICE_REVERB_WALL_COMB_FEEDBACK;

        reverb->wall_combs[index].damping = MANO_VOICE_REVERB_WALL_COMB_DAMPING;
    }

    for (size_t index = 0U; index < MANO_VOICE_REVERB_WALL_ALLPASS_COUNT;
         ++index) {
        if (!reverb_allocate_line(WALL_ALLPASS_DELAYS[index],
                                  &reverb->wall_allpasses[index].buffer)) {
            return MANO_ERR_ALLOC;
        }

        reverb->wall_allpasses[index].size = WALL_ALLPASS_DELAYS[index];
    }

    for (size_t index = 0U; index < MANO_VOICE_REVERB_INDOOR_COMB_COUNT;
         ++index) {
        if (!reverb_allocate_line(INDOOR_COMB_DELAYS[index],
                                  &reverb->indoor_combs[index].buffer)) {
            return MANO_ERR_ALLOC;
        }

        reverb->indoor_combs[index].size = INDOOR_COMB_DELAYS[index];

        reverb->indoor_combs[index].feedback =
            MANO_VOICE_REVERB_INDOOR_COMB_FEEDBACK;

        reverb->indoor_combs[index].damping =
            MANO_VOICE_REVERB_INDOOR_COMB_DAMPING;
    }

    for (size_t index = 0U; index < MANO_VOICE_REVERB_INDOOR_ALLPASS_COUNT;
         ++index) {
        if (!reverb_allocate_line(INDOOR_ALLPASS_DELAYS[index],
                                  &reverb->indoor_allpasses[index].buffer)) {
            return MANO_ERR_ALLOC;
        }

        reverb->indoor_allpasses[index].size = INDOOR_ALLPASS_DELAYS[index];
    }

    if (!reverb_allocate_line(MANO_VOICE_REVERB_INDOOR_ECHO_DELAY,
                              &reverb->indoor_echo_line)) {
        return MANO_ERR_ALLOC;
    }

    return MANO_OK;
}

static void reverb_free_lines(mano_voice_reverb_t *reverb) {
    for (size_t index = 0U; index < MANO_VOICE_REVERB_WALL_COMB_COUNT;
         ++index) {
        free(reverb->wall_combs[index].buffer);
    }

    for (size_t index = 0U; index < MANO_VOICE_REVERB_WALL_ALLPASS_COUNT;
         ++index) {
        free(reverb->wall_allpasses[index].buffer);
    }

    for (size_t index = 0U; index < MANO_VOICE_REVERB_INDOOR_COMB_COUNT;
         ++index) {
        free(reverb->indoor_combs[index].buffer);
    }

    for (size_t index = 0U; index < MANO_VOICE_REVERB_INDOOR_ALLPASS_COUNT;
         ++index) {
        free(reverb->indoor_allpasses[index].buffer);
    }

    free(reverb->indoor_echo_line);
}

mano_status_t mano_voice_reverb_create(mano_voice_reverb_t **out) {
    if (out == NULL) {
        return MANO_ERR_INVALID;
    }

    *out = NULL;

    mano_voice_reverb_t *reverb = calloc(1U, sizeof(*reverb));

    if (reverb == NULL) {
        return MANO_ERR_ALLOC;
    }

    const mano_status_t allocated = reverb_allocate(reverb);

    if (allocated != MANO_OK) {
        reverb_free_lines(reverb);
        free(reverb);
        return allocated;
    }

    *out = reverb;
    return MANO_OK;
}

void mano_voice_reverb_destroy(mano_voice_reverb_t *reverb) {
    if (reverb == NULL) {
        return;
    }

    reverb_free_lines(reverb);
    free(reverb);
}

void mano_voice_reverb_reset(mano_voice_reverb_t *reverb) {
    if (reverb != NULL) {
        reverb_clear(reverb);
    }
}

float mano_voice_reverb_send(mano_voice_reverb_t *reverb, float sample,
                             mano_reverb_send_t mode,
                             mano_wall_filter_t *filter, float wet_gain) {
    if (mode == MANO_REVERB_SEND_WALL || mode == MANO_REVERB_SEND_WALL_INDOOR) {
        filter->state +=
            MANO_VOICE_REVERB_WALL_MUFFLE_ALPHA * (sample - filter->state);

        filter->state = flush_denormal(filter->state);

        reverb->wall_input += filter->state * wet_gain;

        if (mode == MANO_REVERB_SEND_WALL_INDOOR) {
            reverb->indoor_input += filter->state * wet_gain;
        }

        return filter->state;
    }

    if (mode == MANO_REVERB_SEND_INDOOR) {
        reverb->indoor_input += sample * wet_gain;
        return sample;
    }

    return sample;
}

void mano_voice_reverb_frame(mano_voice_reverb_t *reverb,
                             mano_stereo_frame_t frame) {
    if (reverb == NULL || frame.left == NULL || frame.right == NULL) {
        return;
    }

    const float wet = process_wall(reverb) + process_indoor(reverb);

    *frame.left += wet;
    *frame.right += wet;
}
