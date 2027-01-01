#include "manotete/engine/video/android_muxer.h"

#if defined(__ANDROID__)

#include <limits.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL_iostream.h>
#include <SDL3/SDL_properties.h>
#include <media/NdkMediaCodec.h>
#include <media/NdkMediaFormat.h>
#include <media/NdkMediaMuxer.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/engine/platform/file_io_types.h"
#include "manotete/engine/video/android_muxer.h"
#include "manotete/engine/video/pending_samples.h"
#include "manotete/engine/video/temp_name.h"

static const size_t MAX_PENDING_BYTES = (size_t)32U * 1024U * 1024U;

struct mano_android_muxer {
    AMediaMuxer *muxer;
    int video_track;
    int audio_track;
    bool started;

    // The stream keeps the output file open; the muxer writes through the
    // descriptor SDL reported for it, so the stream must outlive the muxer.
    SDL_IOStream *file;

    mano_pending_samples_t *pending;

    // Both paths are NUL-terminated copies the muxer owns, so a caller may
    // hand in a borrowed path or URI that dies with its own call.
    char *target;
    size_t target_size;
    char *temp;
    size_t temp_size;
    bool target_is_uri;
};

static int *track_slot(mano_android_muxer_t *muxer, bool video) {
    return video ? &muxer->video_track : &muxer->audio_track;
}

static char *copy_text(const char *text, size_t size) {
    // The NUL terminator is one byte past the borrowed range, so a size at the
    // top of the address space cannot be represented and is refused outright.
    if (text == NULL || size == 0U || size == SIZE_MAX) {
        return NULL;
    }

    char *block = malloc(size + 1U);

    if (block == NULL) {
        return NULL;
    }

    memcpy(block, text, size);
    block[size] = '\0';
    return block;
}

static void release_muxer(mano_android_muxer_t *muxer) {
    if (muxer->muxer == NULL) {
        return;
    }

    if (muxer->started) {
        (void)AMediaMuxer_stop(muxer->muxer);
        muxer->started = false;
    }

    (void)AMediaMuxer_delete(muxer->muxer);
    muxer->muxer = NULL;
}

// SDL_IOFromFile hands back the descriptor through its properties, so the
// stream keeps the file open for as long as the muxer needs it and closing the
// stream is the one place the file is released; the muxer is always deleted
// first because it flushes on delete.
static void close_file(mano_android_muxer_t *muxer) {
    if (muxer->file != NULL) {
        (void)SDL_CloseIO(muxer->file);
        muxer->file = NULL;
    }
}

static mano_status_t flush_pending(mano_android_muxer_t *muxer) {
    const mano_pending_tracks_t tracks = {muxer->video_track,
                                          muxer->audio_track};

    return mano_pending_samples_flush(muxer->pending, muxer->muxer, tracks);
}

// Frees the staged path without touching the file it names; a finished
// non-URI export keeps that file, because the temporary path was the target.
static void forget_temp(mano_android_muxer_t *muxer) {
    free(muxer->temp);
    muxer->temp = NULL;
    muxer->temp_size = 0U;
}

// Drops the staged path and any file behind it, which is what an aborted
// export leaves behind.
static void discard_temp(mano_android_muxer_t *muxer) {
    if (muxer->temp != NULL) {
        (void)mano_file_io_remove(muxer->temp, muxer->temp_size);
    }

    forget_temp(muxer);
}

static void release_target(mano_android_muxer_t *muxer) {
    free(muxer->target);
    muxer->target = NULL;
    muxer->target_size = 0U;
    muxer->target_is_uri = false;
}

mano_android_muxer_t *mano_android_muxer_create(void) {
    mano_android_muxer_t *muxer = calloc(1U, sizeof(mano_android_muxer_t));

    if (muxer == NULL) {
        return NULL;
    }

    muxer->video_track = -1;
    muxer->audio_track = -1;

    muxer->pending = mano_pending_samples_create();

    if (muxer->pending == NULL) {
        free(muxer);
        return NULL;
    }

    return muxer;
}

void mano_android_muxer_destroy(mano_android_muxer_t *muxer) {
    if (muxer == NULL) {
        return;
    }

    mano_android_muxer_abort(muxer);
    mano_pending_samples_destroy(muxer->pending);
    free(muxer);
}

// Staging an export through the preferences directory is the only way to hand
// a finished file to a content URI: the muxer needs a seekable descriptor,
// which a document-provider URI cannot supply.
static mano_status_t stage_temp(mano_android_muxer_t *muxer) {
    if (!muxer->target_is_uri) {
        muxer->temp = copy_text(muxer->target, muxer->target_size);
        muxer->temp_size = muxer->target_size;
        return muxer->temp != NULL ? MANO_OK : MANO_ERR_ALLOC;
    }

    const mano_text_result_t staged =
        mano_temp_name_make(mano_temp_name_instance());

    if (staged.status != MANO_OK || staged.text == NULL) {
        return staged.status != MANO_OK ? staged.status : MANO_ERR_ALLOC;
    }

    muxer->temp = staged.text;
    muxer->temp_size = strlen(staged.text);
    return MANO_OK;
}

mano_status_t mano_android_muxer_open(mano_android_muxer_t *muxer,
                                      const char *target, size_t target_size) {
    if (muxer == NULL) {
        return MANO_ERR_INVALID;
    }

    release_target(muxer);
    forget_temp(muxer);

    if (target == NULL || target_size == 0U) {
        return MANO_ERR_INVALID;
    }

    muxer->target = copy_text(target, target_size);
    muxer->target_size = target_size;

    if (muxer->target == NULL) {
        mano_android_muxer_abort(muxer);
        return MANO_ERR_ALLOC;
    }

    muxer->target_is_uri =
        mano_file_io_is_content_uri(muxer->target, muxer->target_size);

    mano_pending_samples_set_limit(muxer->pending, MAX_PENDING_BYTES);

    if (stage_temp(muxer) != MANO_OK) {
        mano_android_muxer_abort(muxer);
        return MANO_ERR_IO;
    }

    // "w+b" creates or truncates the file and keeps it readable as well as
    // writable, the same mode the POSIX open used: the muxer seeks back and
    // rewrites its header once the sample table is known.
    muxer->file = SDL_IOFromFile(muxer->temp, "w+b");

    if (muxer->file == NULL) {
        mano_android_muxer_abort(muxer);
        return MANO_ERR_IO;
    }

    const Sint64 number =
        SDL_GetNumberProperty(SDL_GetIOProperties(muxer->file),
                              SDL_PROP_IOSTREAM_FILE_DESCRIPTOR_NUMBER, -1);

    if (number < 0 || number > (Sint64)INT_MAX) {
        mano_android_muxer_abort(muxer);
        return MANO_ERR_IO;
    }

    muxer->muxer =
        AMediaMuxer_new((int)number, AMEDIAMUXER_OUTPUT_FORMAT_MPEG_4);

    if (muxer->muxer == NULL) {
        mano_android_muxer_abort(muxer);
        return MANO_ERR_IO;
    }

    return MANO_OK;
}

bool mano_android_muxer_has_track(const mano_android_muxer_t *muxer,
                                  bool video) {
    return muxer != NULL &&
           (video ? muxer->video_track : muxer->audio_track) >= 0;
}

mano_status_t mano_android_muxer_add_track(mano_android_muxer_t *muxer,
                                           bool video, AMediaFormat *format) {
    if (format == NULL) {
        return MANO_ERR_INVALID;
    }

    if (muxer == NULL || mano_android_muxer_has_track(muxer, video)) {
        (void)AMediaFormat_delete(format);
        return muxer != NULL ? MANO_OK : MANO_ERR_INVALID;
    }

    if (muxer->muxer == NULL) {
        (void)AMediaFormat_delete(format);
        return MANO_ERR_STATE;
    }

    const ssize_t added = AMediaMuxer_addTrack(muxer->muxer, format);

    (void)AMediaFormat_delete(format);

    if (added < 0) {
        return MANO_ERR_IO;
    }

    *track_slot(muxer, video) = (int)added;
    return MANO_OK;
}

mano_status_t mano_android_muxer_ensure_started(mano_android_muxer_t *muxer,
                                                bool require_both) {
    if (muxer == NULL) {
        return MANO_ERR_INVALID;
    }

    if (muxer->started) {
        return MANO_OK;
    }

    const bool has_video = muxer->video_track >= 0;
    const bool has_audio = muxer->audio_track >= 0;

    if ((require_both && (!has_video || !has_audio)) ||
        (!has_video && !has_audio)) {
        return MANO_OK;
    }

    if (muxer->muxer == NULL) {
        return MANO_ERR_STATE;
    }

    if (AMediaMuxer_start(muxer->muxer) != AMEDIA_OK) {
        return MANO_ERR_IO;
    }

    muxer->started = true;
    return flush_pending(muxer);
}

bool mano_android_muxer_started(const mano_android_muxer_t *muxer) {
    return muxer != NULL && muxer->started;
}

mano_status_t mano_android_muxer_write(mano_android_muxer_t *muxer, bool video,
                                       const uint8_t *data,
                                       const AMediaCodecBufferInfo *info) {
    if (muxer == NULL || info == NULL) {
        return MANO_ERR_INVALID;
    }

    if (!muxer->started) {
        return mano_pending_samples_append(muxer->pending, video, info, data);
    }

    const int track = video ? muxer->video_track : muxer->audio_track;

    if (track < 0) {
        return MANO_OK;
    }

    return AMediaMuxer_writeSampleData(muxer->muxer, (size_t)track, data,
                                       info) == AMEDIA_OK
               ? MANO_OK
               : MANO_ERR_IO;
}

static mano_status_t publish_temp(mano_android_muxer_t *muxer) {
    const mano_file_path_pair_t pair = {muxer->temp, muxer->temp_size,
                                        muxer->target, muxer->target_size};

    const mano_status_t copied = mano_file_io_copy_stream(&pair);

    discard_temp(muxer);
    return copied;
}

mano_status_t mano_android_muxer_finish(mano_android_muxer_t *muxer) {
    if (muxer == NULL) {
        return MANO_ERR_INVALID;
    }

    if (mano_android_muxer_ensure_started(muxer, false) != MANO_OK ||
        !muxer->started) {
        mano_android_muxer_abort(muxer);
        return MANO_ERR_IO;
    }

    if (AMediaMuxer_stop(muxer->muxer) != AMEDIA_OK) {
        mano_android_muxer_abort(muxer);
        return MANO_ERR_IO;
    }

    muxer->started = false;

    const bool publish_uri = muxer->target_is_uri;

    release_muxer(muxer);
    close_file(muxer);

    if (!publish_uri) {
        forget_temp(muxer);
        return MANO_OK;
    }

    return publish_temp(muxer);
}

void mano_android_muxer_abort(mano_android_muxer_t *muxer) {
    if (muxer == NULL) {
        return;
    }

    release_muxer(muxer);
    close_file(muxer);
    discard_temp(muxer);
    release_target(muxer);
}

#else

// MediaCodec only exists on Android; the declaration keeps this translation
// unit non-empty elsewhere.
extern int mano_android_muxer_stub;

#endif
