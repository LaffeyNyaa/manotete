#include "manotete/game/video/pcm_block_reader.h"

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

struct mano_video_pcm_block_reader {
    SDL_IOStream *pcm;
};

mano_video_pcm_block_reader_t *
mano_video_pcm_block_reader_create(SDL_IOStream *pcm) {
    if (pcm == NULL) {
        return NULL;
    }

    mano_video_pcm_block_reader_t *reader = calloc(1U, sizeof(*reader));

    if (reader == NULL) {
        return NULL;
    }

    reader->pcm = pcm;
    return reader;
}

void mano_video_pcm_block_reader_destroy(
    mano_video_pcm_block_reader_t *reader) {
    free(reader);
}

size_t mano_video_pcm_block_reader_read(mano_video_pcm_block_reader_t *reader,
                                        const int16_t *buffer, size_t frames) {
    if (reader == NULL || buffer == NULL) {
        return 0U;
    }

    const size_t wanted = frames * 2U;

    const size_t bytes =
        SDL_ReadIO(reader->pcm, buffer, wanted * sizeof(int16_t));

    const size_t count = bytes / sizeof(int16_t);

    if (count < wanted) {
        memset(buffer + count, 0, (wanted - count) * sizeof(int16_t));
    }

    return count;
}
