#include "manotete/engine/media/ogg_stream.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <ogg/ogg.h>
#include <vorbis/codec.h>
#include <vorbis/vorbisfile.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/platform/file_io.h"

// Per-channel comparison pages read while seeking to a PCM frame.
#define MANO_OGG_STREAM_LINK_INDEX -1

struct mano_ogg_stream {
    uint8_t *data;
    size_t size;
    size_t position;
    OggVorbis_File file;
    bool file_open;
};

static size_t read_ogg_memory(void *destination, size_t size, size_t count,
                              void *source) {
    mano_ogg_stream_t *stream = source;

    if (destination == NULL || stream == NULL) {
        return 0U;
    }

    if (size != 0U && count > (SIZE_MAX / size)) {
        return 0U;
    }

    const size_t requested = size * count;
    const size_t total = stream->size;

    const size_t available =
        stream->position < total ? total - stream->position : 0U;

    const size_t read = requested < available ? requested : available;

    if (read > 0U && stream->data != NULL) {
        memcpy(destination, stream->data + stream->position, read);
        stream->position += read;
    }

    return read;
}

static int seek_ogg_memory(void *source, ogg_int64_t offset, int whence) {
    mano_ogg_stream_t *stream = source;

    if (stream == NULL) {
        return -1;
    }

    const ogg_int64_t size = (ogg_int64_t)stream->size;
    ogg_int64_t target = 0;

    switch (whence) {
    case SEEK_SET:
        target = offset;
        break;

    case SEEK_CUR:
        target = (ogg_int64_t)stream->position + offset;
        break;

    case SEEK_END:
        target = size + offset;
        break;

    default:
        return -1;
    }

    if (target < 0 || target > size) {
        return -1;
    }

    stream->position = (size_t)target;
    return 0;
}

static int close_ogg_memory(void *source) {
    (void)source;
    return 0;
}

static long tell_ogg_memory(void *source) {
    const mano_ogg_stream_t *stream = source;
    return stream == NULL ? 0L : (long)stream->position;
}

mano_status_t mano_ogg_stream_open(const char *path, size_t path_size,
                                   mano_ogg_stream_t **out) {
    if (out == NULL || path == NULL || path_size == 0U) {
        return MANO_ERR_INVALID;
    }

    *out = NULL;

    const mano_bytes_result_t loaded = mano_file_io_read(path, path_size);

    if (loaded.status != MANO_OK) {
        free(loaded.data);
        return loaded.status;
    }

    if (loaded.size == 0U || loaded.data == NULL) {
        free(loaded.data);
        return MANO_ERR_PARSE;
    }

    mano_ogg_stream_t *stream = calloc(1U, sizeof(*stream));

    if (stream == NULL) {
        free(loaded.data);
        return MANO_ERR_ALLOC;
    }

    stream->data = loaded.data;
    stream->size = loaded.size;

    const ov_callbacks callbacks = {
        .read_func = &read_ogg_memory,
        .seek_func = &seek_ogg_memory,
        .close_func = &close_ogg_memory,
        .tell_func = &tell_ogg_memory,
    };

    if (ov_open_callbacks(stream, &stream->file, NULL, 0, callbacks) != 0) {
        free(stream->data);
        free(stream);
        return MANO_ERR_PARSE;
    }

    stream->file_open = true;
    *out = stream;
    return MANO_OK;
}

void mano_ogg_stream_destroy(mano_ogg_stream_t *stream) {
    if (stream == NULL) {
        return;
    }

    if (stream->file_open) {
        ov_clear(&stream->file);
    }

    free(stream->data);
    free(stream);
}

int mano_ogg_stream_channels(const mano_ogg_stream_t *stream) {
    if (stream == NULL) {
        return 0;
    }

    const vorbis_info *format =
        ov_info((OggVorbis_File *)&stream->file, MANO_OGG_STREAM_LINK_INDEX);

    return format == NULL ? 0 : format->channels;
}

int mano_ogg_stream_sample_rate(const mano_ogg_stream_t *stream) {
    if (stream == NULL) {
        return 0;
    }

    const vorbis_info *format =
        ov_info((OggVorbis_File *)&stream->file, MANO_OGG_STREAM_LINK_INDEX);

    return format == NULL ? 0 : (int)format->rate;
}

int64_t mano_ogg_stream_frame_count(mano_ogg_stream_t *stream) {
    if (stream == NULL) {
        return -1;
    }

    return (int64_t)ov_pcm_total(&stream->file, MANO_OGG_STREAM_LINK_INDEX);
}

long mano_ogg_stream_read(mano_ogg_stream_t *stream, float ***planes,
                          int frames) {
    if (stream == NULL || planes == NULL) {
        return -1L;
    }

    int bitstream = 0;

    return ov_read_float(&stream->file, planes, frames, &bitstream);
}

bool mano_ogg_stream_rewind(mano_ogg_stream_t *stream) {
    if (stream == NULL) {
        return false;
    }

    return ov_pcm_seek(&stream->file, 0) == 0;
}
