#include "manotete/engine/platform/zip_reader.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#include <SDL3/SDL.h>

struct mano_zip_reader {
    SDL_IOStream *stream;
    uint64_t size;
    uint64_t cursor;
    bool opened;
};

static bool stream_seek(SDL_IOStream *stream, uint64_t position) {
    if (position > (uint64_t)INT64_MAX) {
        return false;
    }

    const Sint64 target = (Sint64)position;
    return SDL_SeekIO(stream, target, SDL_IO_SEEK_SET) == target;
}

mano_zip_reader_t *mano_zip_reader_create(SDL_IOStream *stream) {
    if (stream == NULL) {
        return NULL;
    }

    mano_zip_reader_t *reader = calloc(1U, sizeof(mano_zip_reader_t));

    if (reader == NULL) {
        return NULL;
    }

    reader->stream = stream;

    // The stream's length decides every later bound, so a stream whose size
    // cannot be read leaves the reader invalid rather than reading a size of
    // zero. A stream that measures to zero is still a readable (if useless)
    // archive, so the measurement itself, not the size, decides validity.
    SDL_ClearError();
    const Sint64 size = SDL_GetIOSize(stream);

    if (size >= 0) {
        reader->size = (uint64_t)size;
        reader->opened = true;
    }

    (void)stream_seek(stream, 0U);
    return reader;
}

void mano_zip_reader_destroy(mano_zip_reader_t *reader) { free(reader); }

bool mano_zip_reader_valid(const mano_zip_reader_t *reader) {
    return reader != NULL && reader->opened;
}

uint64_t mano_zip_reader_size(const mano_zip_reader_t *reader) {
    return reader == NULL ? 0U : reader->size;
}

mano_status_t mano_zip_reader_seek(mano_zip_reader_t *reader,
                                   uint64_t position) {
    if (reader == NULL || position > reader->size) {
        return MANO_ERR_RANGE;
    }

    if (!stream_seek(reader->stream, position)) {
        return MANO_ERR_IO;
    }

    reader->cursor = position;
    return MANO_OK;
}

mano_status_t mano_zip_reader_read(mano_zip_reader_t *reader, void *data,
                                   size_t size) {
    if (reader == NULL || (data == NULL && size != 0U)) {
        return MANO_ERR_INVALID;
    }

    if ((uint64_t)size > reader->size - reader->cursor) {
        return MANO_ERR_RANGE;
    }

    if (size == 0U) {
        return MANO_OK;
    }

    SDL_ClearError();

    if (SDL_ReadIO(reader->stream, data, size) != size) {
        return MANO_ERR_IO;
    }

    reader->cursor += (uint64_t)size;
    return MANO_OK;
}
