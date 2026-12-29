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

bool mano_zip_writer_write(mano_zip_writer_t *writer, const void *data,
                           size_t size) {
    if (writer == NULL || (data == NULL && size != 0U)) {
        return false;
    }

    if (writer->position > UINT64_MAX - (uint64_t)size) {
        return false;
    }

    if (size > 0U) {
        SDL_ClearError();

        if (SDL_WriteIO(writer->stream, data, size) != size) {
            return false;
        }
    }

    writer->position += (uint64_t)size;
    return true;
}

uint64_t mano_zip_writer_position(const mano_zip_writer_t *writer) {
    return writer == NULL ? 0U : writer->position;
}

bool mano_zip_writer_finish(mano_zip_writer_t *writer) {
    if (writer == NULL) {
        return false;
    }

    SDL_ClearError();
    return SDL_FlushIO(writer->stream);
}
