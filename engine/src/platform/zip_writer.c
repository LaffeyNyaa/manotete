#include "manotete/engine/platform/zip_writer.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#include <SDL3/SDL.h>

struct mano_zip_writer {
    SDL_IOStream *stream;
    uint64_t position;
};

mano_zip_writer_t *mano_zip_writer_create(SDL_IOStream *stream) {
    if (stream == NULL) {
        return NULL;
    }

    mano_zip_writer_t *writer = calloc(1U, sizeof(mano_zip_writer_t));

    if (writer == NULL) {
        return NULL;
    }

    writer->stream = stream;
    return writer;
}

void mano_zip_writer_destroy(mano_zip_writer_t *writer) { free(writer); }

bool mano_zip_writer_valid(const mano_zip_writer_t *writer) {
    // The stream belongs to the caller, so only its own failure state can make
    // the writer unusable; a NULL handle is never valid.
    return writer != NULL &&
           SDL_GetIOStatus(writer->stream) != SDL_IO_STATUS_ERROR;
}

mano_status_t mano_zip_writer_write(mano_zip_writer_t *writer, const void *data,
                                    size_t size) {
    if (writer == NULL || (data == NULL && size != 0U)) {
        return MANO_ERR_INVALID;
    }

    if (writer->position > UINT64_MAX - (uint64_t)size) {
        return MANO_ERR_RANGE;
    }

    if (size > 0U) {
        SDL_ClearError();

        if (SDL_WriteIO(writer->stream, data, size) != size) {
            return MANO_ERR_IO;
        }
    }

    writer->position += (uint64_t)size;
    return MANO_OK;
}

uint64_t mano_zip_writer_position(const mano_zip_writer_t *writer) {
    return writer == NULL ? 0U : writer->position;
}

mano_status_t mano_zip_writer_finish(mano_zip_writer_t *writer) {
    if (writer == NULL) {
        return MANO_ERR_INVALID;
    }

    SDL_ClearError();
    return SDL_FlushIO(writer->stream) ? MANO_OK : MANO_ERR_IO;
}
