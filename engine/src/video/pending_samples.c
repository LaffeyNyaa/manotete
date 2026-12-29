#include "manotete/engine/video/pending_samples.h"

#if defined(__ANDROID__)

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <media/NdkMediaCodec.h>
#include <media/NdkMediaMuxer.h>

// One copied packet, stored by value; the packet owns its bytes pointer, so the
// list releases each entry before clearing.
typedef struct pending_packet {
    bool video;
    int64_t presentation_time;
    uint32_t flags;
    uint8_t *bytes;
    size_t size;
} pending_packet;

// The growable list the encoder feeds before the muxer starts. It is declared
// here rather than shared: one holder exists, and its growth policy is part of
// this file.
typedef struct pending_packet_list {
    pending_packet *items;
    size_t count;
    size_t capacity;
} pending_packet_list;

struct mano_pending_samples {
    pending_packet_list packets;
    size_t bytes;
    size_t limit;
};

// Doubling keeps the cost of a held packet amortized constant; the floor of
// eight covers the few packets a codec emits before its first track appears.
static bool reserve_one(pending_packet_list *list) {
    if (list->count < list->capacity) {
        return true;
    }

    size_t capacity = list->capacity == 0U ? 8U : list->capacity * 2U;

    if (capacity <= list->capacity ||
        capacity > SIZE_MAX / sizeof(pending_packet)) {
        return false;
    }

    pending_packet *grown = realloc(list->items, capacity * sizeof(*grown));

    if (grown == NULL) {
        return false;
    }

    list->items = grown;
    list->capacity = capacity;
    return true;
}

static void release_list(pending_packet_list *list) {
    for (size_t index = 0U; index < list->count; ++index) {
        free(list->items[index].bytes);
    }

    free(list->items);
    list->items = NULL;
    list->count = 0U;
    list->capacity = 0U;
}

mano_pending_samples_t *mano_pending_samples_create(void) {
    return calloc(1U, sizeof(mano_pending_samples_t));
}

void mano_pending_samples_destroy(mano_pending_samples_t *samples) {
    if (samples == NULL) {
        return;
    }

    release_list(&samples->packets);
    free(samples);
}

void mano_pending_samples_set_limit(mano_pending_samples_t *samples,
                                    size_t limit) {
    if (samples != NULL) {
        samples->limit = limit;
    }
}

bool mano_pending_samples_append(mano_pending_samples_t *samples, bool video,
                                 const AMediaCodecBufferInfo *info,
                                 const uint8_t *data) {
    if (samples == NULL || info == NULL || info->size < 0) {
        return false;
    }

    const size_t size = (size_t)info->size;

    if (size > 0U && data == NULL) {
        return false;
    }

    // The subtraction form cannot wrap when a huge packet arrives: `bytes`
    // never passes `limit`, so anything above the remaining room is refused.
    if (samples->bytes > samples->limit ||
        size > samples->limit - samples->bytes) {
        return false;
    }

    pending_packet packet = {0};

    packet.video = video;
    packet.presentation_time = info->presentationTimeUs;
    packet.flags = info->flags;
    packet.size = size;

    if (size > 0U) {
        packet.bytes = malloc(size);

        if (packet.bytes == NULL) {
            return false;
        }

        memcpy(packet.bytes, data, size);
    }

    if (!reserve_one(&samples->packets)) {
        free(packet.bytes);
        return false;
    }

    samples->packets.items[samples->packets.count] = packet;
    ++samples->packets.count;

    samples->bytes += size;
    return true;
}

bool mano_pending_samples_flush(mano_pending_samples_t *samples,
                                AMediaMuxer *muxer,
                                mano_pending_tracks_t tracks) {
    if (samples == NULL || muxer == NULL) {
        return false;
    }

    for (size_t index = 0U; index < samples->packets.count; ++index) {
        const pending_packet *packet = &samples->packets.items[index];

        const int track = packet->video ? tracks.video : tracks.audio;

        // A track that never appeared is dropped rather than misfiled.
        if (track < 0) {
            continue;
        }

        AMediaCodecBufferInfo info = {0};

        info.presentationTimeUs = packet->presentation_time;
        info.flags = packet->flags;
        info.size = (int32_t)packet->size;

        if (AMediaMuxer_writeSampleData(muxer, (size_t)track, packet->bytes,
                                        &info) != AMEDIA_OK) {
            return false;
        }
    }

    release_list(&samples->packets);
    samples->bytes = 0U;
    return true;
}

#else

// MediaCodec only exists on Android; the declaration keeps this translation
// unit non-empty elsewhere.
extern int mano_pending_samples_stub;

#endif
