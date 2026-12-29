#include "manotete/engine/platform/raw_zlib.h"

#include <limits.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

// zlib only declares its read pointer as `const Bytef *` under this macro, so
// a borrowed const source needs no cast that would drop the qualifier.
#define ZLIB_CONST

// The installed zconf.h tests HAVE_UNISTD_H with no default, which -Wundef
// turns into a diagnostic from inside the third-party header.
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wundef"
#elif defined(__GNUC__)
#pragma GCC diagnostic ignored "-Wundef"
#endif

#include <zlib.h>

#if defined(__clang__)
#pragma clang diagnostic pop
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

#define MANO_RAW_ZLIB_CHUNK 16384U
#define MANO_RAW_ZLIB_INITIAL 1024U

struct mano_raw_zlib {
    z_stream stream;
    uint8_t window[MANO_RAW_ZLIB_CHUNK];
    bool deflating;
    bool started;
};

// zlib counts input in a 32-bit field, so one attachment covers at most this
// many bytes; a longer source has to be refused rather than truncated.
static bool input_fits(size_t size) { return size <= (size_t)UINT_MAX; }

static void attach_input(z_stream *stream, const uint8_t *source,
                         size_t source_size) {
    stream->next_in = source;
    stream->avail_in = (uInt)source_size;
}

mano_raw_zlib_t *mano_raw_zlib_create(void) {
    return calloc(1U, sizeof(mano_raw_zlib_t));
}

void mano_raw_zlib_destroy(mano_raw_zlib_t *pump) {
    if (pump == NULL) {
        return;
    }

    if (pump->started) {
        if (pump->deflating) {
            (void)deflateEnd(&pump->stream);
        } else {
            (void)inflateEnd(&pump->stream);
        }
    }

    free(pump);
}

mano_status_t mano_raw_zlib_start_inflate(mano_raw_zlib_t *pump,
                                          const uint8_t *source,
                                          size_t source_size) {
    if (pump == NULL || (source == NULL && source_size != 0U)) {
        return MANO_ERR_INVALID;
    }

    if (pump->started) {
        return MANO_ERR_STATE;
    }

    if (!input_fits(source_size)) {
        return MANO_ERR_RANGE;
    }

    // A negative window size asks zlib for the header-less DEFLATE form: the
    // same stream a ZIP entry and the embed scripts carry.
    if (inflateInit2(&pump->stream, -MAX_WBITS) != Z_OK) {
        return MANO_ERR_ALLOC;
    }

    pump->started = true;
    attach_input(&pump->stream, source, source_size);
    return MANO_OK;
}

mano_status_t mano_raw_zlib_start_deflate(mano_raw_zlib_t *pump,
                                          const uint8_t *source,
                                          size_t source_size) {
    if (pump == NULL || (source == NULL && source_size != 0U)) {
        return MANO_ERR_INVALID;
    }

    if (pump->started) {
        return MANO_ERR_STATE;
    }

    if (!input_fits(source_size)) {
        return MANO_ERR_RANGE;
    }

    const int started =
        deflateInit2(&pump->stream, Z_BEST_COMPRESSION, Z_DEFLATED, -MAX_WBITS,
                     8, Z_DEFAULT_STRATEGY);

    if (started != Z_OK) {
        return MANO_ERR_ALLOC;
    }

    pump->deflating = true;
    pump->started = true;
    attach_input(&pump->stream, source, source_size);
    return MANO_OK;
}

mano_status_t mano_raw_zlib_step(mano_raw_zlib_t *pump,
                                 const uint8_t **out_data, size_t *out_size,
                                 bool *ended) {
    if (pump == NULL || out_data == NULL || out_size == NULL || ended == NULL ||
        !pump->started) {
        return MANO_ERR_INVALID;
    }

    pump->stream.next_out = pump->window;
    pump->stream.avail_out = (uInt)sizeof(pump->window);

    // Inflate consumes whatever it was given; deflate is asked to finish the
    // whole output in the calls this module makes.
    const int flush = pump->deflating ? Z_FINISH : Z_NO_FLUSH;

    const int status = pump->deflating ? deflate(&pump->stream, flush)
                                       : inflate(&pump->stream, flush);

    *out_data = pump->window;
    *out_size = sizeof(pump->window) - (size_t)pump->stream.avail_out;
    *ended = status == Z_STREAM_END;

    switch (status) {
    case Z_OK:
    case Z_STREAM_END:
        return MANO_OK;
    case Z_BUF_ERROR:
        // Inflate reports this after draining its input with room left in the
        // window, which is exactly the state a chunked caller feeds again;
        // deflate has no more input to take, so it would repeat forever.
        if (!pump->deflating && pump->stream.avail_in == 0U &&
            pump->stream.avail_out > 0U) {
            return MANO_OK;
        }

        return pump->deflating ? MANO_ERR_STATE : MANO_ERR_PARSE;
    case Z_MEM_ERROR:
        return MANO_ERR_ALLOC;
    default:
        return pump->deflating ? MANO_ERR_STATE : MANO_ERR_PARSE;
    }
}

bool mano_raw_zlib_wants_more_input(const mano_raw_zlib_t *pump) {
    if (pump == NULL || !pump->started) {
        return false;
    }

    return pump->stream.avail_in == 0U && pump->stream.avail_out > 0U;
}

bool mano_raw_zlib_has_unconsumed_input(const mano_raw_zlib_t *pump) {
    if (pump == NULL || !pump->started) {
        return false;
    }

    return pump->stream.avail_in != 0U;
}

mano_status_t mano_raw_zlib_feed(mano_raw_zlib_t *pump, const uint8_t *source,
                                 size_t source_size) {
    if (pump == NULL || (source == NULL && source_size != 0U)) {
        return MANO_ERR_INVALID;
    }

    if (!pump->started || pump->deflating) {
        return MANO_ERR_STATE;
    }

    if (pump->stream.avail_in != 0U) {
        return MANO_ERR_STATE;
    }

    if (!input_fits(source_size)) {
        return MANO_ERR_RANGE;
    }

    attach_input(&pump->stream, source, source_size);
    return MANO_OK;
}

mano_status_t mano_raw_zlib_inflate_span(const uint8_t *source,
                                         size_t source_size, uint8_t *out,
                                         size_t out_size, size_t *written) {
    if (written == NULL || (source == NULL && source_size != 0U) ||
        (out == NULL && out_size != 0U)) {
        return MANO_ERR_INVALID;
    }

    if (source_size == 0U) {
        if (out_size != 0U) {
            return MANO_ERR_PARSE;
        }

        *written = 0U;
        return MANO_OK;
    }

    mano_raw_zlib_t *pump = mano_raw_zlib_create();

    if (pump == NULL) {
        return MANO_ERR_ALLOC;
    }

    mano_status_t status =
        mano_raw_zlib_start_inflate(pump, source, source_size);

    size_t cursor = 0U;
    bool ended = false;

    while (status == MANO_OK && !ended) {
        const uint8_t *window = NULL;
        size_t window_size = 0U;

        status = mano_raw_zlib_step(pump, &window, &window_size, &ended);

        if (status != MANO_OK) {
            break;
        }

        if (window_size > out_size - cursor) {
            status = MANO_ERR_RANGE;
            break;
        }

        if (window_size != 0U) {
            memcpy(out + cursor, window, window_size);
            cursor += window_size;
        }

        if (!ended && mano_raw_zlib_wants_more_input(pump)) {
            status = MANO_ERR_PARSE;
        }
    }

    // A stream that still holds input after its end carries bytes this entry
    // never promised, which makes the surrounding record untrustworthy.
    if (status == MANO_OK &&
        (cursor != out_size || mano_raw_zlib_has_unconsumed_input(pump))) {
        status = MANO_ERR_PARSE;
    }

    mano_raw_zlib_destroy(pump);

    if (status != MANO_OK) {
        return status;
    }

    *written = cursor;
    return MANO_OK;
}

mano_bytes_result_t mano_raw_zlib_inflate(const uint8_t *source,
                                          size_t source_size,
                                          size_t expected_size) {
    if (source == NULL && source_size != 0U) {
        return (mano_bytes_result_t){MANO_ERR_INVALID, NULL, 0U};
    }

    uint8_t *output = expected_size == 0U ? NULL : malloc(expected_size);

    if (expected_size != 0U && output == NULL) {
        return (mano_bytes_result_t){MANO_ERR_ALLOC, NULL, 0U};
    }

    size_t written = 0U;

    const mano_status_t status = mano_raw_zlib_inflate_span(
        source, source_size, output, expected_size, &written);

    if (status != MANO_OK) {
        free(output);
        return (mano_bytes_result_t){status, NULL, 0U};
    }

    return (mano_bytes_result_t){MANO_OK, output, written};
}

mano_bytes_result_t mano_raw_zlib_deflate(const uint8_t *source,
                                          size_t source_size) {
    if (source == NULL && source_size != 0U) {
        return (mano_bytes_result_t){MANO_ERR_INVALID, NULL, 0U};
    }

    mano_raw_zlib_t *pump = mano_raw_zlib_create();

    if (pump == NULL) {
        return (mano_bytes_result_t){MANO_ERR_ALLOC, NULL, 0U};
    }

    mano_status_t status =
        mano_raw_zlib_start_deflate(pump, source, source_size);

    uint8_t *output = NULL;
    size_t capacity = 0U;
    size_t cursor = 0U;
    bool ended = false;

    while (status == MANO_OK && !ended) {
        const uint8_t *window = NULL;
        size_t window_size = 0U;

        status = mano_raw_zlib_step(pump, &window, &window_size, &ended);

        if (status != MANO_OK) {
            break;
        }

        if (window_size != 0U) {
            const size_t needed = cursor + window_size;

            if (needed < cursor) {
                status = MANO_ERR_ALLOC;
                break;
            }

            if (needed > capacity) {
                const size_t grown =
                    capacity == 0U
                        ? (needed > MANO_RAW_ZLIB_INITIAL
                               ? needed
                               : MANO_RAW_ZLIB_INITIAL)
                        : (capacity > SIZE_MAX / 2U ? needed : capacity * 2U);

                uint8_t *replaced = realloc(output, grown);

                if (replaced == NULL) {
                    status = MANO_ERR_ALLOC;
                    break;
                }

                output = replaced;
                capacity = grown;
            }

            memcpy(output + cursor, window, window_size);
            cursor += window_size;
        } else if (!ended) {
            // A deflate call that produced nothing with a free window will
            // never answer, so the loop stops instead of spinning.
            status = MANO_ERR_STATE;
        }
    }

    mano_raw_zlib_destroy(pump);

    if (status != MANO_OK) {
        free(output);
        return (mano_bytes_result_t){status, NULL, 0U};
    }

    return (mano_bytes_result_t){MANO_OK, output, cursor};
}

uint32_t mano_raw_zlib_crc32(uint32_t state, const uint8_t *data, size_t size) {
    if (data == NULL && size != 0U) {
        return state;
    }

    // zlib folds the running value through a 32-bit count per call, so a long
    // payload has to arrive in pieces it can count.
    uLong running = (uLong)state;
    size_t offset = 0U;

    while (offset < size) {
        const size_t span =
            size - offset < (size_t)UINT_MAX ? size - offset : (size_t)UINT_MAX;

        running = crc32(running, data + offset, (uInt)span);
        offset += span;
    }

    return (uint32_t)running;
}
