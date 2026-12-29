#include "manotete/engine/media/voice_mixer.h"

#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/media/audio_state.h"
#include "manotete/engine/media/audio_types.h"
#include "manotete/engine/media/audio_voice.h"
#include "manotete/engine/media/clip.h"
#include "manotete/engine/media/state_guard.h"
#include "manotete/engine/media/voice_reverb.h"

#define MANO_VOICE_MIXER_CHANNELS 2U

typedef struct voice_mixer_utterance {
    uint32_t id;
    float *samples;
    size_t sample_count;
    int sample_rate;
    double position;
    float source_position[3];
    uint64_t source_context;
    mano_wall_filter_t filter;
    mano_voice_gains_t target;
    mano_reverb_send_t send;
    float gain_left;
    float gain_right;
    bool ended;
    bool dry;
} voice_mixer_utterance;

typedef struct voice_mixer_channel {
    uint32_t speaker;
    const void *owner;
    voice_mixer_utterance *utterances;
    size_t count;
    size_t capacity;
    size_t first;
} voice_mixer_channel;

struct mano_voice_mixer {
    SDL_Mutex *lock;
    voice_mixer_channel *channels;
    size_t channel_count;
    size_t channel_capacity;
    mano_voice_listener_t listener;
    mano_voice_rule_t rule;
    float volume;
    mano_voice_reverb_t *reverb;
};

// Copies `count` mono samples into a fresh block; returns NULL on allocation
// failure, which the caller reports as ERR_ALLOC.
static float *voice_mixer_copy_samples(const float *samples, size_t count) {
    if (count == 0U) {
        return NULL;
    }

    if (count > (SIZE_MAX / sizeof(float))) {
        return NULL;
    }

    float *copy = malloc(count * sizeof(float));

    if (copy != NULL && samples != NULL) {
        memcpy(copy, samples, count * sizeof(float));
    }

    return copy;
}

static void voice_mixer_utterance_dispose(voice_mixer_utterance *utterance) {
    free(utterance->samples);
    utterance->samples = NULL;
    utterance->sample_count = 0U;
}

// Ensures the channel's utterance deque has room for one more element at its
// tail; the deque is a circular array that grows by doubling.
static bool voice_mixer_channel_reserve(voice_mixer_channel *channel) {
    if (channel->count < channel->capacity) {
        return true;
    }

    const size_t capacity =
        channel->capacity == 0U ? 4U : channel->capacity * 2U;

    if (capacity < channel->capacity ||
        capacity > (SIZE_MAX / sizeof(*channel->utterances))) {
        return false;
    }

    voice_mixer_utterance *grown = calloc(capacity, sizeof(*grown));

    if (grown == NULL) {
        return false;
    }

    for (size_t index = 0U; index < channel->count; ++index) {
        grown[index] =
            channel->utterances[(channel->first + index) % channel->capacity];
    }

    free(channel->utterances);
    channel->utterances = grown;
    channel->capacity = capacity;
    channel->first = 0U;
    return true;
}

static voice_mixer_utterance *
voice_mixer_channel_push(voice_mixer_channel *channel) {
    if (!voice_mixer_channel_reserve(channel)) {
        return NULL;
    }

    voice_mixer_utterance *slot =
        &channel->utterances[(channel->first + channel->count) %
                             channel->capacity];

    memset(slot, 0, sizeof(*slot));
    ++channel->count;
    return slot;
}

static void voice_mixer_channel_pop(voice_mixer_channel *channel) {
    if (channel->count == 0U) {
        return;
    }

    voice_mixer_utterance *front = &channel->utterances[channel->first];

    voice_mixer_utterance_dispose(front);
    ++channel->first;

    if (channel->first >= channel->capacity) {
        channel->first = 0U;
    }

    --channel->count;
}

static voice_mixer_utterance *
voice_mixer_channel_front(voice_mixer_channel *channel) {
    if (channel->count == 0U) {
        return NULL;
    }

    return &channel->utterances[channel->first];
}

static voice_mixer_utterance *
voice_mixer_channel_back(voice_mixer_channel *channel) {
    if (channel->count == 0U) {
        return NULL;
    }

    return &channel->utterances[(channel->first + channel->count - 1U) %
                                channel->capacity];
}

static void voice_mixer_channel_dispose(voice_mixer_channel *channel) {
    while (channel->count > 0U) {
        voice_mixer_channel_pop(channel);
    }

    free(channel->utterances);
    memset(channel, 0, sizeof(*channel));
}

static void voice_mixer_remove_channel(mano_voice_mixer_t *mixer,
                                       size_t index) {
    voice_mixer_channel_dispose(&mixer->channels[index]);
    --mixer->channel_count;

    for (size_t move = index; move < mixer->channel_count; ++move) {
        mixer->channels[move] = mixer->channels[move + 1U];
    }
}

static voice_mixer_channel *voice_mixer_find_channel(mano_voice_mixer_t *mixer,
                                                     uint32_t speaker,
                                                     const void *owner) {
    for (size_t index = 0U; index < mixer->channel_count; ++index) {
        if (mixer->channels[index].speaker == speaker &&
            mixer->channels[index].owner == owner) {
            return &mixer->channels[index];
        }
    }

    return NULL;
}

static voice_mixer_channel *
voice_mixer_create_channel(mano_voice_mixer_t *mixer, uint32_t speaker,
                           const void *owner) {
    if (mixer->channel_count == mixer->channel_capacity) {
        const size_t capacity =
            mixer->channel_capacity == 0U ? 4U : mixer->channel_capacity * 2U;

        if (capacity < mixer->channel_capacity ||
            capacity > (SIZE_MAX / sizeof(*mixer->channels))) {
            return NULL;
        }

        voice_mixer_channel *grown =
            realloc(mixer->channels, capacity * sizeof(*grown));

        if (grown == NULL) {
            return NULL;
        }

        mixer->channels = grown;
        mixer->channel_capacity = capacity;
    }

    voice_mixer_channel *channel = &mixer->channels[mixer->channel_count];
    memset(channel, 0, sizeof(*channel));
    channel->speaker = speaker;
    channel->owner = owner;
    ++mixer->channel_count;
    return channel;
}

static mano_voice_acoustics_t
voice_mixer_acoustic_for(const mano_voice_rule_t *rule, float volume,
                         const mano_voice_pose_t *source,
                         const mano_voice_listener_t *listener) {
    mano_voice_acoustics_t acoustics;

    if (rule->function != NULL) {
        acoustics = rule->function(source, listener, rule->user);
    } else {
        const float centre = sqrtf(0.5F);

        acoustics.gains.left = centre;
        acoustics.gains.right = centre;
        acoustics.send = MANO_REVERB_SEND_DRY;
    }

    acoustics.gains.left *= volume;
    acoustics.gains.right *= volume;
    return acoustics;
}

static bool voice_mixer_render_frame(mano_voice_mixer_t *mixer,
                                     voice_mixer_channel *channel,
                                     float *destination) {
    while (channel->count > 0U) {
        voice_mixer_utterance *utterance = voice_mixer_channel_front(channel);

        const size_t available = utterance->sample_count;
        const size_t source_frame = (size_t)utterance->position;

        if (utterance->ended && source_frame >= available) {
            voice_mixer_channel_pop(channel);
            continue;
        }

        if (!utterance->ended && source_frame + 1U >= available) {
            return false;
        }

        utterance->gain_left +=
            (utterance->target.left - utterance->gain_left) *
            MANO_VOICE_GAIN_SMOOTHING;

        utterance->gain_right +=
            (utterance->target.right - utterance->gain_right) *
            MANO_VOICE_GAIN_SMOOTHING;

        const double ratio =
            (double)utterance->sample_rate / (double)MANO_AUDIO_RATE;

        const float *samples = utterance->samples;
        float sample = 0.0F;
        bool closing = false;

        if (source_frame + 1U >= available) {
            sample = samples[source_frame];
            closing = true;
        } else {
            // Linear interpolation muffled speech resampled from below 48 kHz;
            // cubic is bit-identical at a 1:1 rate and fixes that case.
            const float s1 = samples[source_frame];
            const float s2 = samples[source_frame + 1U];

            const float s0 =
                source_frame > 0U ? samples[source_frame - 1U] : s1;

            const float s3 =
                source_frame + 2U < available ? samples[source_frame + 2U] : s2;

            const float t = (float)(utterance->position - (double)source_frame);
            const float t2 = t * t;
            const float t3 = t2 * t;

            sample =
                0.5F * ((2.0F * s1) + ((-s0 + s2) * t) +
                        (((2.0F * s0) - (5.0F * s1) + (4.0F * s2) - s3) * t2) +
                        ((-s0 + (3.0F * s1) - (3.0F * s2) + s3) * t3));
        }

        utterance->position += ratio;

        const mano_reverb_send_t mode =
            utterance->dry ? MANO_REVERB_SEND_DRY : utterance->send;

        const float mono_gain =
            0.5F * (utterance->gain_left + utterance->gain_right);

        const float mixed = mano_voice_reverb_send(
            mixer->reverb, sample, mode, &utterance->filter, mono_gain);

        destination[0] += mixed * utterance->gain_left;
        destination[1] += mixed * utterance->gain_right;

        if (closing) {
            voice_mixer_channel_pop(channel);
        }

        return true;
    }

    return false;
}

mano_status_t mano_voice_mixer_create(SDL_Mutex *mutex,
                                      mano_voice_mixer_t **out) {
    if (out == NULL) {
        return MANO_ERR_INVALID;
    }

    *out = NULL;

    mano_voice_mixer_t *mixer = calloc(1U, sizeof(*mixer));

    if (mixer == NULL) {
        return MANO_ERR_ALLOC;
    }

    mixer->lock = mutex;
    mixer->volume = 1.0F;

    const mano_status_t created = mano_voice_reverb_create(&mixer->reverb);

    if (created != MANO_OK) {
        free(mixer);
        return created;
    }

    *out = mixer;
    return MANO_OK;
}

void mano_voice_mixer_destroy(mano_voice_mixer_t *mixer) {
    if (mixer == NULL) {
        return;
    }

    for (size_t index = 0U; index < mixer->channel_count; ++index) {
        voice_mixer_channel_dispose(&mixer->channels[index]);
    }

    free(mixer->channels);
    mano_voice_reverb_destroy(mixer->reverb);
    free(mixer);
}

mano_status_t mano_voice_mixer_append_voice(mano_voice_mixer_t *mixer,
                                            mano_voice_identity_t identity,
                                            const mano_clip_t *chunk,
                                            const mano_voice_pose_t *source,
                                            bool last, const void *owner) {
    if (mixer == NULL || chunk == NULL || source == NULL) {
        return MANO_ERR_INVALID;
    }

    const float *samples = mano_clip_const_samples(chunk);
    const size_t sample_count = mano_clip_sample_count(chunk);
    const int sample_rate = mano_clip_sample_rate(chunk);

    if ((sample_count > 0U && sample_rate <= 0) ||
        (sample_count == 0U && !last)) {
        return MANO_OK;
    }

    mano_state_guard_t guard = mano_state_guard_enter(mixer->lock);

    voice_mixer_channel *channel =
        voice_mixer_find_channel(mixer, identity.speaker, owner);

    if (sample_count == 0U) {
        if (channel != NULL) {
            for (size_t index = 0U; index < channel->count; ++index) {
                voice_mixer_utterance *queued =
                    &channel->utterances[(channel->first + index) %
                                         channel->capacity];

                if (queued->id == identity.utterance) {
                    queued->ended = true;
                }
            }
        }

        mano_state_guard_leave(&guard);
        return MANO_OK;
    }

    if (channel == NULL) {
        channel = voice_mixer_create_channel(mixer, identity.speaker, owner);

        if (channel == NULL) {
            mano_state_guard_leave(&guard);
            return MANO_ERR_ALLOC;
        }
    }

    voice_mixer_utterance *newest = voice_mixer_channel_back(channel);

    if (newest != NULL && newest->id == identity.utterance && !newest->ended) {
        if (sample_count > SIZE_MAX - newest->sample_count ||
            newest->sample_count + sample_count > (SIZE_MAX / sizeof(float))) {
            mano_state_guard_leave(&guard);
            return MANO_ERR_RANGE;
        }

        const size_t total = newest->sample_count + sample_count;
        float *grown = realloc(newest->samples, total * sizeof(float));

        if (grown == NULL) {
            mano_state_guard_leave(&guard);
            return MANO_ERR_ALLOC;
        }

        memcpy(grown + newest->sample_count, samples,
               sample_count * sizeof(float));

        newest->samples = grown;
        newest->sample_count = total;
        newest->ended = last;

        mano_state_guard_leave(&guard);
        return MANO_OK;
    }

    // A lost terminal chunk leaves its utterance unfinished and blocks every
    // later chunk of the speaker behind it, so end it here.
    if (newest != NULL && !newest->ended) {
        newest->ended = true;
    }

    if (voice_mixer_channel_reserve(channel) == false) {
        mano_state_guard_leave(&guard);
        return MANO_ERR_ALLOC;
    }

    float *copy = voice_mixer_copy_samples(samples, sample_count);

    if (copy == NULL) {
        // A sample block that could not be copied leaves the queue unchanged.
        mano_state_guard_leave(&guard);
        return MANO_ERR_ALLOC;
    }

    voice_mixer_utterance *created = voice_mixer_channel_push(channel);

    if (created == NULL) {
        free(copy);
        mano_state_guard_leave(&guard);
        return MANO_ERR_ALLOC;
    }

    created->id = identity.utterance;
    created->samples = copy;
    created->sample_count = sample_count;
    created->sample_rate = sample_rate;
    created->position = 0.0;
    created->source_position[0] = source->position[0];
    created->source_position[1] = source->position[1];
    created->source_position[2] = source->position[2];
    created->source_context = source->context;

    const mano_voice_acoustics_t acoustics = voice_mixer_acoustic_for(
        &mixer->rule, mixer->volume, source, &mixer->listener);

    created->target = acoustics.gains;
    created->send = acoustics.send;
    created->ended = last;

    mano_state_guard_leave(&guard);
    return MANO_OK;
}

mano_status_t mano_voice_mixer_append_dry_voice(mano_voice_mixer_t *mixer,
                                                const mano_clip_t *chunk,
                                                const void *owner) {
    if (mixer == NULL || chunk == NULL) {
        return MANO_ERR_INVALID;
    }

    const float *samples = mano_clip_const_samples(chunk);
    const size_t sample_count = mano_clip_sample_count(chunk);
    const int sample_rate = mano_clip_sample_rate(chunk);

    if (sample_count == 0U || sample_rate <= 0) {
        return MANO_OK;
    }

    float *copy = voice_mixer_copy_samples(samples, sample_count);

    if (copy == NULL) {
        return MANO_ERR_ALLOC;
    }

    mano_state_guard_t guard = mano_state_guard_enter(mixer->lock);

    const float gain = sqrtf(0.5F) * mixer->volume;

    voice_mixer_channel *channel = voice_mixer_find_channel(mixer, 0U, owner);

    if (channel == NULL) {
        channel = voice_mixer_create_channel(mixer, 0U, owner);

        if (channel == NULL) {
            mano_state_guard_leave(&guard);
            free(copy);
            return MANO_ERR_ALLOC;
        }
    }

    voice_mixer_utterance *created = voice_mixer_channel_push(channel);

    if (created == NULL) {
        mano_state_guard_leave(&guard);
        free(copy);
        return MANO_ERR_ALLOC;
    }

    created->samples = copy;
    created->sample_count = sample_count;
    created->sample_rate = sample_rate;
    created->dry = true;
    created->ended = true;
    created->target.left = gain;
    created->target.right = gain;
    created->gain_left = gain;
    created->gain_right = gain;

    mano_state_guard_leave(&guard);
    return MANO_OK;
}

void mano_voice_mixer_stop_voices(mano_voice_mixer_t *mixer,
                                  const void *owner) {
    if (mixer == NULL) {
        return;
    }

    mano_state_guard_t guard = mano_state_guard_enter(mixer->lock);

    if (owner == NULL) {
        for (size_t index = 0U; index < mixer->channel_count; ++index) {
            voice_mixer_channel_dispose(&mixer->channels[index]);
        }

        mixer->channel_count = 0U;
        mano_voice_reverb_reset(mixer->reverb);
        mano_state_guard_leave(&guard);
        return;
    }

    size_t index = 0U;

    while (index < mixer->channel_count) {
        if (mixer->channels[index].owner == owner) {
            voice_mixer_remove_channel(mixer, index);
        } else {
            ++index;
        }
    }

    if (mixer->channel_count == 0U) {
        mano_voice_reverb_reset(mixer->reverb);
    }

    mano_state_guard_leave(&guard);
}

void mano_voice_mixer_set_rule(mano_voice_mixer_t *mixer,
                               mano_voice_rule_t rule) {
    if (mixer == NULL) {
        return;
    }

    mano_state_guard_t guard = mano_state_guard_enter(mixer->lock);

    mixer->rule = rule;

    mano_state_guard_leave(&guard);
}

void mano_voice_mixer_set_listener(mano_voice_mixer_t *mixer,
                                   const mano_voice_listener_t *listener) {
    if (mixer == NULL || listener == NULL) {
        return;
    }

    mano_state_guard_t guard = mano_state_guard_enter(mixer->lock);

    mixer->listener = *listener;

    mano_state_guard_leave(&guard);
}

void mano_voice_mixer_set_volume(mano_voice_mixer_t *mixer, float volume) {
    if (mixer == NULL) {
        return;
    }

    mano_state_guard_t guard = mano_state_guard_enter(mixer->lock);

    mixer->volume = SDL_clamp(volume, 0.0F, 1.0F);

    mano_state_guard_leave(&guard);
}

void mano_voice_mixer_mix(mano_voice_mixer_t *mixer, float *buffer,
                          size_t frames) {
    if (mixer == NULL || buffer == NULL) {
        return;
    }

    const mano_voice_listener_t snapshot = mixer->listener;

    for (size_t index = 0U; index < mixer->channel_count; ++index) {
        voice_mixer_channel *channel = &mixer->channels[index];

        for (size_t slot = 0U; slot < channel->count; ++slot) {
            voice_mixer_utterance *utterance =
                &channel
                     ->utterances[(channel->first + slot) % channel->capacity];

            if (utterance->dry) {
                const float gain = sqrtf(0.5F) * mixer->volume;
                utterance->target.left = gain;
                utterance->target.right = gain;
                continue;
            }

            const mano_voice_pose_t source = {{utterance->source_position[0],
                                               utterance->source_position[1],
                                               utterance->source_position[2]},
                                              utterance->source_context};

            const mano_voice_acoustics_t acoustics = voice_mixer_acoustic_for(
                &mixer->rule, mixer->volume, &source, &snapshot);

            utterance->target = acoustics.gains;
            utterance->send = acoustics.send;
        }
    }

    const size_t stride = (size_t)MANO_VOICE_MIXER_CHANNELS;

    for (size_t frame = 0U; frame < frames; ++frame) {
        float *destination = buffer + (frame * stride);

        for (size_t index = 0U; index < mixer->channel_count; ++index) {
            voice_mixer_render_frame(mixer, &mixer->channels[index],
                                     destination);
        }

        mano_stereo_frame_t stereo = {&destination[0], &destination[1]};
        mano_voice_reverb_frame(mixer->reverb, stereo);
    }
}

size_t mano_voice_mixer_channel_count(const mano_voice_mixer_t *mixer) {
    return mixer == NULL ? 0U : mixer->channel_count;
}
