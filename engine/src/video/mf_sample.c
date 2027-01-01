#include "manotete/engine/video/mf_sample.h"

#if defined(_WIN32)

#include <stdbool.h>
#include <stdlib.h>

#define NOMINMAX
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <windows.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/video/mf_com_ptr.h"
#include "manotete/engine/video/mf_sample_types.h"

struct mano_mf_sample {
    IMFMediaBuffer *buffer;
    IMFSample *sample;
};

mano_mf_sample_t *mano_mf_sample_create(void) {
    return calloc(1U, sizeof(mano_mf_sample_t));
}

void mano_mf_sample_destroy(mano_mf_sample_t *sample) {
    if (sample == NULL) {
        return;
    }

    MANO_MF_COM_RELEASE(sample->sample);
    MANO_MF_COM_RELEASE(sample->buffer);
    free(sample);
}

mano_status_t mano_mf_sample_lock(mano_mf_sample_t *sample, DWORD byte_count,
                                  BYTE **data) {
    if (sample == NULL || data == NULL) {
        return MANO_ERR_INVALID;
    }

    *data = NULL;

    MANO_MF_COM_RELEASE(sample->buffer);

    if (FAILED(MFCreateMemoryBuffer(byte_count, &sample->buffer))) {
        return MANO_ERR_IO;
    }

    DWORD capacity = 0;

    if (FAILED(sample->buffer->lpVtbl->Lock(sample->buffer, data, &capacity,
                                            NULL))) {
        return MANO_ERR_IO;
    }

    if (*data == NULL || capacity < byte_count) {
        (void)sample->buffer->lpVtbl->Unlock(sample->buffer);
        *data = NULL;
        return MANO_ERR_IO;
    }

    return MANO_OK;
}

mano_status_t mano_mf_sample_write(mano_mf_sample_t *sample,
                                   IMFSinkWriter *writer,
                                   const mano_mf_sample_request_t *request) {
    if (sample == NULL || writer == NULL || request == NULL ||
        sample->buffer == NULL) {
        return MANO_ERR_INVALID;
    }

    if (FAILED(sample->buffer->lpVtbl->Unlock(sample->buffer))) {
        return MANO_ERR_IO;
    }

    if (FAILED(sample->buffer->lpVtbl->SetCurrentLength(sample->buffer,
                                                        request->byte_count))) {
        return MANO_ERR_IO;
    }

    MANO_MF_COM_RELEASE(sample->sample);

    if (FAILED(MFCreateSample(&sample->sample)) ||
        FAILED(sample->sample->lpVtbl->AddBuffer(sample->sample,
                                                 sample->buffer))) {
        return MANO_ERR_IO;
    }

    if (FAILED(sample->sample->lpVtbl->SetSampleTime(sample->sample,
                                                     request->start)) ||
        FAILED(sample->sample->lpVtbl->SetSampleDuration(sample->sample,
                                                         request->duration))) {
        return MANO_ERR_IO;
    }

    return SUCCEEDED(writer->lpVtbl->WriteSample(writer, request->stream,
                                                 sample->sample))
               ? MANO_OK
               : MANO_ERR_IO;
}

#else

// Media Foundation only exists on Windows; the declaration keeps this
// translation unit non-empty elsewhere.
extern int mano_mf_sample_stub;

#endif
