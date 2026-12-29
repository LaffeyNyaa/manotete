#include "manotete/engine/media/audio_music.h"

#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#include <SDL3/SDL.h>

#define MANO_MUSIC_RING_CHANNELS 2U

// Milliseconds the writer waits while the ring is full before retrying.
#define MANO_MUSIC_RING_WAIT_MS 1U

struct mano_music_ring {
    float *data;
    size_t capacity;
    atomic_size_t references;
    atomic_uint_fast64_t read;
    atomic_uint_fast64_t write;
    atomic_int sample_rate;
    atomic_bool loop;
    atomic_bool cancel;
    atomic_bool ended;
    atomic_bool failed;
};

mano_music_ring_t *mano_music_ring_create(size_t frame_capacity) {
    if (frame_capacity == 0U || frame_capacity > (SIZE_MAX / sizeof(float)) /
                                                     MANO_MUSIC_RING_CHANNELS) {
        return NULL;
    }

    mano_music_ring_t *ring = calloc(1U, sizeof(*ring));

    if (ring == NULL) {
        return NULL;
    }

    ring->data =
        calloc(frame_capacity * MANO_MUSIC_RING_CHANNELS, sizeof(float));

    if (ring->data == NULL) {
        free(ring);
        return NULL;
    }

    ring->capacity = frame_capacity;
    atomic_init(&ring->references, 1U);
    atomic_init(&ring->read, 0U);
    atomic_init(&ring->write, 0U);
    atomic_init(&ring->sample_rate, 0);
    atomic_init(&ring->loop, false);
    atomic_init(&ring->cancel, false);
    atomic_init(&ring->ended, false);
    atomic_init(&ring->failed, false);
    return ring;
}

void mano_music_ring_retain(mano_music_ring_t *ring) {
    if (ring != NULL) {
        (void)atomic_fetch_add(&ring->references, 1U);
    }
}

void mano_music_ring_release(mano_music_ring_t *ring) {
    if (ring == NULL) {
        return;
    }

    if (atomic_fetch_sub(&ring->references, 1U) == 1U) {
        free(ring->data);
        free(ring);
    }
}

size_t mano_music_ring_capacity(const mano_music_ring_t *ring) {
    return ring == NULL ? 0U : ring->capacity;
}

void mano_music_ring_set_sample_rate(mano_music_ring_t *ring, int rate) {
    if (ring != NULL) {
        atomic_store_explicit(&ring->sample_rate, rate, memory_order_release);
    }
}

int mano_music_ring_sample_rate(const mano_music_ring_t *ring) {
    return ring == NULL
               ? 0
               : atomic_load_explicit(&ring->sample_rate, memory_order_acquire);
}

void mano_music_ring_set_loop(mano_music_ring_t *ring, bool loop) {
    if (ring != NULL) {
        atomic_store_explicit(&ring->loop, loop, memory_order_release);
    }
}

bool mano_music_ring_loop(const mano_music_ring_t *ring) {
    return ring != NULL &&
           atomic_load_explicit(&ring->loop, memory_order_acquire);
}

void mano_music_ring_set_cancel(mano_music_ring_t *ring, bool cancel) {
    if (ring != NULL) {
        atomic_store_explicit(&ring->cancel, cancel, memory_order_release);
    }
}

bool mano_music_ring_cancel(const mano_music_ring_t *ring) {
    return ring != NULL &&
           atomic_load_explicit(&ring->cancel, memory_order_acquire);
}

void mano_music_ring_set_ended(mano_music_ring_t *ring, bool ended) {
    if (ring != NULL) {
        atomic_store_explicit(&ring->ended, ended, memory_order_release);
    }
}

bool mano_music_ring_ended(const mano_music_ring_t *ring) {
    return ring != NULL &&
           atomic_load_explicit(&ring->ended, memory_order_acquire);
}

void mano_music_ring_set_failed(mano_music_ring_t *ring, bool failed) {
    if (ring != NULL) {
        atomic_store_explicit(&ring->failed, failed, memory_order_release);
    }
}

bool mano_music_ring_failed(const mano_music_ring_t *ring) {
    return ring != NULL &&
           atomic_load_explicit(&ring->failed, memory_order_acquire);
}

uint64_t mano_music_ring_read(const mano_music_ring_t *ring) {
    return ring == NULL ? 0U
                        : (uint64_t)atomic_load_explicit(&ring->read,
                                                         memory_order_acquire);
}

void mano_music_ring_set_read(mano_music_ring_t *ring, uint64_t position) {
    if (ring != NULL) {
        atomic_store_explicit(&ring->read, position, memory_order_release);
    }
}

uint64_t mano_music_ring_write_position(const mano_music_ring_t *ring) {
    return ring == NULL ? 0U
                        : (uint64_t)atomic_load_explicit(&ring->write,
                                                         memory_order_acquire);
}

void mano_music_ring_set_write(mano_music_ring_t *ring, uint64_t position) {
    if (ring != NULL) {
        atomic_store_explicit(&ring->write, position, memory_order_release);
    }
}

float mano_music_ring_sample(const mano_music_ring_t *ring,
                             uint64_t frame_index, size_t channel) {
    if (ring == NULL || channel >= MANO_MUSIC_RING_CHANNELS) {
        return 0.0F;
    }

    const size_t slot = (size_t)(frame_index % (uint64_t)ring->capacity);

    return ring->data[(slot * MANO_MUSIC_RING_CHANNELS) + channel];
}

uint64_t mano_music_ring_write(mano_music_ring_t *ring,
                               const float *interleaved, size_t frame_count,
                               uint64_t write) {
    if (ring == NULL || interleaved == NULL) {
        return write;
    }

    const size_t capacity = ring->capacity;
    size_t done = 0U;

    while (done < frame_count && !mano_music_ring_cancel(ring)) {
        const uint64_t used = write - mano_music_ring_read(ring);

        const size_t available =
            used >= (uint64_t)capacity ? 0U : capacity - (size_t)used;

        if (available == 0U) {
            SDL_Delay(MANO_MUSIC_RING_WAIT_MS);
            continue;
        }

        const size_t remaining = frame_count - done;
        const size_t chunk = remaining < available ? remaining : available;

        for (size_t frame = 0U; frame < chunk; ++frame) {
            const size_t slot = (size_t)((write + frame) % (uint64_t)capacity);
            const size_t source = (done + frame) * MANO_MUSIC_RING_CHANNELS;

            ring->data[(slot * MANO_MUSIC_RING_CHANNELS)] = interleaved[source];

            ring->data[(slot * MANO_MUSIC_RING_CHANNELS) + 1U] =
                interleaved[source + 1U];
        }

        done += chunk;
        write += (uint64_t)chunk;
        atomic_store_explicit(&ring->write, write, memory_order_release);
    }

    return write;
}

void mano_music_ring_end(mano_music_ring_t *ring) {
    if (ring != NULL) {
        atomic_store_explicit(&ring->ended, true, memory_order_release);
    }
}

void mano_music_ring_fail(mano_music_ring_t *ring) {
    if (ring != NULL) {
        atomic_store_explicit(&ring->failed, true, memory_order_release);
        atomic_store_explicit(&ring->ended, true, memory_order_release);
    }
}
