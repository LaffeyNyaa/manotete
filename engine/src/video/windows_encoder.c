#include "manotete/engine/video/windows_encoder.h"

#if defined(_WIN32)

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define NOMINMAX
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <windows.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/engine/video/encoder.h"
#include "manotete/engine/video/encoder_base_types.h"
#include "manotete/engine/video/encoder_types.h"
#include "manotete/engine/video/mf_com_ptr.h"
#include "manotete/engine/video/mf_foundation.h"
#include "manotete/engine/video/mf_media_type.h"
#include "manotete/engine/video/mf_media_type_types.h"
#include "manotete/engine/video/mf_sample.h"
#include "manotete/engine/video/mf_sample_types.h"
#include "manotete/engine/video/platform_encoder.h"
#include "manotete/engine/video/video_bitrate.h"

static const int64_t ENCODER_TIME_BASE = 10000000;

typedef struct {
    IMFSinkWriter *writer;
    IMFByteStream *stream;
    DWORD video_stream;
    DWORD audio_stream;
    bool video_ready;
    bool audio_ready;
    int width;
    int height;
    int frame_rate;
    char *path;
} windows_encoder_state;

// Media Foundation opens files through the wide-character API, so the UTF-8
// path the game keeps is widened here exactly as the platform file adapter
// does; a path with an embedded NUL or invalid UTF-8 yields NULL and the open
// fails cleanly.
static wchar_t *widen_path(const char *path) {
    if (path == NULL || path[0] == '\0') {
        return NULL;
    }

    const size_t length = strlen(path);

    if (length > (size_t)INT32_MAX) {
        return NULL;
    }

    const int needed = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path,
                                           (int)length, NULL, 0);

    if (needed <= 0) {
        return NULL;
    }

    wchar_t *wide = malloc(((size_t)needed + 1U) * sizeof(wchar_t));

    if (wide == NULL) {
        return NULL;
    }

    const int written = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path,
                                            (int)length, wide, needed);

    if (written != needed) {
        free(wide);
        return NULL;
    }

    wide[needed] = L'\0';
    return wide;
}

static void release_output(windows_encoder_state *state) {
    MANO_MF_COM_RELEASE(state->writer);
    MANO_MF_COM_RELEASE(state->stream);
}

static void remove_output(const windows_encoder_state *state) {
    if (state->path != NULL && state->path[0] != '\0') {
        (void)mano_file_io_remove(state->path, strlen(state->path));
    }
}

static mano_status_t fail(mano_encoder_t *encoder,
                          mano_encoder_failure_t failure) {
    mano_encoder_record_error(encoder, failure);
    return MANO_ERR_IO;
}

static mano_status_t create_video_stream(windows_encoder_state *state) {
    const mano_mf_video_mode_t mode = {state->width, state->height,
                                       state->frame_rate};

    const mano_profile_t profile = {state->width, state->height,
                                    state->frame_rate};

    mano_mf_media_type_t *const output = mano_mf_media_type_create();

    mano_mf_media_type_t *const input = mano_mf_media_type_create();

    bool created = false;

    if (output == NULL || input == NULL) {
        goto cleanup;
    }

    if (mano_mf_media_type_create_video(output, &MFVideoFormat_H264, mode) !=
            MANO_OK ||
        mano_mf_media_type_set_uint32(output, &MF_MT_AVG_BITRATE,
                                      (UINT32)mano_bitrate(profile)) !=
            MANO_OK) {
        goto cleanup;
    }

    if (FAILED(state->writer->lpVtbl->AddStream(state->writer,
                                                mano_mf_media_type_get(output),
                                                &state->video_stream))) {
        goto cleanup;
    }

    if (mano_mf_media_type_create_video_input(input, mode) != MANO_OK) {
        goto cleanup;
    }

    if (FAILED(state->writer->lpVtbl->SetInputMediaType(
            state->writer, state->video_stream, mano_mf_media_type_get(input),
            NULL))) {
        goto cleanup;
    }

    state->video_ready = true;
    created = true;

cleanup:
    mano_mf_media_type_destroy(input);

    mano_mf_media_type_destroy(output);
    return created ? MANO_OK : MANO_ERR_IO;
}

static mano_status_t create_audio_stream(windows_encoder_state *state) {
    mano_mf_media_type_t *const output = mano_mf_media_type_create();

    mano_mf_media_type_t *const input = mano_mf_media_type_create();

    bool created = false;

    if (output == NULL || input == NULL) {
        goto cleanup;
    }

    if (mano_mf_media_type_create_audio_output(output) != MANO_OK) {
        goto cleanup;
    }

    if (FAILED(state->writer->lpVtbl->AddStream(state->writer,
                                                mano_mf_media_type_get(output),
                                                &state->audio_stream))) {
        goto cleanup;
    }

    if (mano_mf_media_type_create_audio_input(input) != MANO_OK) {
        goto cleanup;
    }

    if (FAILED(state->writer->lpVtbl->SetInputMediaType(
            state->writer, state->audio_stream, mano_mf_media_type_get(input),
            NULL))) {
        goto cleanup;
    }

    state->audio_ready = true;
    created = true;

cleanup:
    mano_mf_media_type_destroy(input);

    mano_mf_media_type_destroy(output);
    return created ? MANO_OK : MANO_ERR_IO;
}

static mano_status_t create_output(windows_encoder_state *state) {
    IMFAttributes *attributes = NULL;
    wchar_t *native = widen_path(state->path);
    bool created = false;

    if (native == NULL) {
        return MANO_ERR_IO;
    }

    if (FAILED(MFCreateFile(MF_ACCESSMODE_READWRITE,
                            MF_OPENMODE_DELETE_IF_EXIST, MF_FILEFLAGS_NONE,
                            native, &state->stream))) {
        goto cleanup;
    }

    if (FAILED(MFCreateAttributes(&attributes, 3U))) {
        goto cleanup;
    }

    if (FAILED(attributes->lpVtbl->SetGUID(attributes,
                                           &MF_TRANSCODE_CONTAINERTYPE,
                                           &MFTranscodeContainerType_MPEG4)) ||
        FAILED(attributes->lpVtbl->SetUINT32(
            attributes, &MF_SINK_WRITER_DISABLE_THROTTLING, TRUE))) {
        goto cleanup;
    }

    if (FAILED(MFCreateSinkWriterFromURL(NULL, state->stream, attributes,
                                         &state->writer))) {
        goto cleanup;
    }

    if (create_video_stream(state) != MANO_OK ||
        create_audio_stream(state) != MANO_OK) {
        goto cleanup;
    }

    if (FAILED(state->writer->lpVtbl->BeginWriting(state->writer))) {
        goto cleanup;
    }

    created = true;

cleanup:
    MANO_MF_COM_RELEASE(attributes);

    free(native);
    return created ? MANO_OK : MANO_ERR_IO;
}

static void *windows_create(void) {
    return calloc(1U, sizeof(windows_encoder_state));
}

static void windows_destroy(void *platform) {
    windows_encoder_state *state = platform;

    if (state == NULL) {
        return;
    }

    release_output(state);
    free(state->path);
    free(state);
}

static int64_t windows_time_base(void) { return ENCODER_TIME_BASE; }

static mano_status_t windows_do_open(mano_encoder_t *encoder, void *platform,
                                     const mano_encoder_config_t *settings) {
    windows_encoder_state *state = platform;

    state->width = settings->width;
    state->height = settings->height;
    state->frame_rate = settings->frame_rate;

    free(state->path);

    // The handle keeps its own copy, because `settings` is borrowed for the
    // call while `cancel` and `finish` read the path again long after.
    const size_t length = strlen(settings->path);
    state->path = malloc(length + 1U);

    if (state->path == NULL) {
        return fail(encoder, MANO_ENCODER_FAILURE_OPEN_FAILED);
    }

    memcpy(state->path, settings->path, length + 1U);

    if (!mano_mf_ready()) {
        return fail(encoder, MANO_ENCODER_FAILURE_OPEN_FAILED);
    }

    if (create_output(state) != MANO_OK) {
        release_output(state);
        remove_output(state);
        return fail(encoder, MANO_ENCODER_FAILURE_OPEN_FAILED);
    }

    return MANO_OK;
}

static mano_status_t windows_do_write_video(mano_encoder_t *encoder,
                                            void *platform,
                                            const mano_frame_request_t *frame) {
    windows_encoder_state *state = platform;

    if (!state->video_ready || state->writer == NULL || frame == NULL ||
        frame->rgba == NULL) {
        return fail(encoder, MANO_ENCODER_FAILURE_VIDEO_FAILED);
    }

    if (!mano_mf_com_ready()) {
        return fail(encoder, MANO_ENCODER_FAILURE_VIDEO_FAILED);
    }

    const size_t pixel_count = (size_t)state->width * (size_t)state->height;

    if (pixel_count == 0U || pixel_count > (SIZE_MAX / 4U) ||
        pixel_count * 4U > (size_t)UINT32_MAX) {
        return fail(encoder, MANO_ENCODER_FAILURE_VIDEO_FAILED);
    }

    const DWORD byte_count = (DWORD)(pixel_count * 4U);

    mano_mf_sample_t *sample = mano_mf_sample_create();

    BYTE *destination = NULL;
    bool written = false;

    if (sample == NULL) {
        goto cleanup;
    }

    if (!mano_mf_sample_lock(sample, byte_count, &destination)) {
        goto cleanup;
    }

    // Media Foundation's RGB32 input reads blue first, while the frame arrives
    // as RGBA rows, so every texel swaps its red and blue channels in place.
    for (size_t pixel = 0U; pixel < pixel_count; ++pixel) {
        const uint8_t *const source = frame->rgba + pixel * 4U;
        BYTE *const target = destination + pixel * 4U;

        target[0] = source[2];
        target[1] = source[1];
        target[2] = source[0];
        target[3] = source[3];
    }

    const mano_mf_sample_request_t request = {
        state->video_stream, byte_count, frame->timestamp, frame->duration};

    written = mano_mf_sample_write(sample, state->writer, &request) == MANO_OK;

cleanup:
    mano_mf_sample_destroy(sample);

    if (!written) {
        return fail(encoder, MANO_ENCODER_FAILURE_VIDEO_FAILED);
    }

    return MANO_OK;
}

static mano_status_t windows_do_write_audio(mano_encoder_t *encoder,
                                            void *platform, const int16_t *pcm,
                                            size_t frames) {
    windows_encoder_state *state = platform;

    if (!state->audio_ready || state->writer == NULL || pcm == NULL) {
        return fail(encoder, MANO_ENCODER_FAILURE_AUDIO_FAILED);
    }

    if (!mano_mf_com_ready()) {
        return fail(encoder, MANO_ENCODER_FAILURE_AUDIO_FAILED);
    }

    if (frames > ((size_t)UINT32_MAX / MANO_AUDIO_BYTES_PER_FRAME)) {
        return fail(encoder, MANO_ENCODER_FAILURE_AUDIO_FAILED);
    }

    const DWORD byte_count = (DWORD)(frames * MANO_AUDIO_BYTES_PER_FRAME);

    mano_mf_sample_t *sample = mano_mf_sample_create();

    BYTE *destination = NULL;
    bool written = false;

    if (sample == NULL) {
        goto cleanup;
    }

    if (!mano_mf_sample_lock(sample, byte_count, &destination)) {
        goto cleanup;
    }

    memcpy(destination, pcm, (size_t)byte_count);

    const int64_t start = mano_encoder_audio_timestamp(encoder);

    mano_encoder_advance_audio(encoder, (int64_t)frames);

    const int64_t duration = mano_encoder_audio_timestamp(encoder) - start;

    const mano_mf_sample_request_t request = {state->audio_stream, byte_count,
                                              start, duration};

    written = mano_mf_sample_write(sample, state->writer, &request) == MANO_OK;

cleanup:
    mano_mf_sample_destroy(sample);

    if (!written) {
        return fail(encoder, MANO_ENCODER_FAILURE_AUDIO_FAILED);
    }

    return MANO_OK;
}

static mano_status_t windows_do_finish(mano_encoder_t *encoder,
                                       void *platform) {
    windows_encoder_state *state = platform;

    if (state->writer == NULL) {
        return fail(encoder, MANO_ENCODER_FAILURE_FINISH_FAILED);
    }

    if (!mano_mf_com_ready()) {
        return fail(encoder, MANO_ENCODER_FAILURE_FINISH_FAILED);
    }

    const HRESULT finalized = state->writer->lpVtbl->Finalize(state->writer);

    release_output(state);

    if (FAILED(finalized) ||
        mano_encoder_error(encoder) != MANO_ENCODER_FAILURE_NONE) {
        (void)fail(encoder, MANO_ENCODER_FAILURE_FINISH_FAILED);
        remove_output(state);
        return MANO_ERR_IO;
    }

    return MANO_OK;
}

static void windows_do_cancel(mano_encoder_t *encoder, void *platform) {
    (void)encoder;
    windows_encoder_state *state = platform;

    release_output(state);
    remove_output(state);
}

const mano_platform_encoder_ops_t mano_windows_ops = {
    windows_create,    windows_destroy,        windows_time_base,
    windows_do_open,   windows_do_write_video, windows_do_write_audio,
    windows_do_finish, windows_do_cancel,
};

#else

// Media Foundation only exists on Windows; the declaration keeps this
// translation unit non-empty elsewhere.
extern int mano_windows_encoder_stub;

#endif
