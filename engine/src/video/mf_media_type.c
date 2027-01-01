#include "manotete/engine/video/mf_media_type.h"

#if defined(_WIN32)

#include <stdbool.h>
#include <stdlib.h>

#define NOMINMAX
#include <mfapi.h>
#include <mfidl.h>
#include <windows.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/video/mf_com_ptr.h"
#include "manotete/engine/video/mf_media_type_types.h"
#include "manotete/engine/video/platform_encoder.h"

static const UINT32 AUDIO_BITS_PER_SAMPLE = 16U;
static const UINT32 AUDIO_AAC_BYTES_PER_SECOND = 16000U;
static const UINT32 AUDIO_AAC_PROFILE_LEVEL = 0x29U;

struct mano_mf_media_type {
    IMFMediaType *type;
};

mano_mf_media_type_t *mano_mf_media_type_create(void) {
    return calloc(1U, sizeof(mano_mf_media_type_t));
}

void mano_mf_media_type_destroy(mano_mf_media_type_t *media_type) {
    if (media_type == NULL) {
        return;
    }

    MANO_MF_COM_RELEASE(media_type->type);
    free(media_type);
}

// Media Foundation packs two attribute words into one UINT64, high word first:
// the frame size is (width, height) and a ratio is (numerator, denominator).
static HRESULT set_pair(IMFMediaType *type, const GUID *key, UINT32 high,
                        UINT32 low) {
    const UINT64 packed = ((UINT64)high << 32U) | (UINT64)low;
    return type->lpVtbl->SetUINT64(type, key, packed);
}

static mano_status_t create_type(mano_mf_media_type_t *media_type) {
    MANO_MF_COM_RELEASE(media_type->type);
    return SUCCEEDED(MFCreateMediaType(&media_type->type)) ? MANO_OK
                                                           : MANO_ERR_IO;
}

static void fill_video_type(IMFMediaType *type, const GUID *subtype,
                            mano_mf_video_mode_t mode) {
    type->lpVtbl->SetGUID(type, &MF_MT_MAJOR_TYPE, &MFMediaType_Video);
    type->lpVtbl->SetGUID(type, &MF_MT_SUBTYPE, subtype);

    type->lpVtbl->SetUINT32(type, &MF_MT_INTERLACE_MODE,
                            MFVideoInterlace_Progressive);

    (void)set_pair(type, &MF_MT_FRAME_SIZE, (UINT32)mode.width,
                   (UINT32)mode.height);

    (void)set_pair(type, &MF_MT_FRAME_RATE, (UINT32)mode.frame_rate, 1U);
    (void)set_pair(type, &MF_MT_PIXEL_ASPECT_RATIO, 1U, 1U);
}

mano_status_t mano_mf_media_type_create_video(mano_mf_media_type_t *media_type,
                                              const GUID *subtype,
                                              mano_mf_video_mode_t mode) {
    if (media_type == NULL || subtype == NULL ||
        create_type(media_type) != MANO_OK) {
        return MANO_ERR_IO;
    }

    fill_video_type(media_type->type, subtype, mode);
    return MANO_OK;
}

mano_status_t
mano_mf_media_type_create_video_input(mano_mf_media_type_t *media_type,
                                      mano_mf_video_mode_t mode) {
    if (mano_mf_media_type_create_video(media_type, &MFVideoFormat_RGB32,
                                        mode) != MANO_OK) {
        return MANO_ERR_IO;
    }

    return mano_mf_media_type_set_uint32(media_type, &MF_MT_DEFAULT_STRIDE,
                                         (UINT32)mode.width * 4U);
}

mano_status_t
mano_mf_media_type_create_audio_output(mano_mf_media_type_t *media_type) {
    if (media_type == NULL || create_type(media_type) != MANO_OK) {
        return MANO_ERR_IO;
    }

    IMFMediaType *const type = media_type->type;

    type->lpVtbl->SetGUID(type, &MF_MT_MAJOR_TYPE, &MFMediaType_Audio);
    type->lpVtbl->SetGUID(type, &MF_MT_SUBTYPE, &MFAudioFormat_AAC);

    type->lpVtbl->SetUINT32(type, &MF_MT_AUDIO_BITS_PER_SAMPLE,
                            AUDIO_BITS_PER_SAMPLE);

    type->lpVtbl->SetUINT32(type, &MF_MT_AUDIO_SAMPLES_PER_SECOND,
                            (UINT32)MANO_AUDIO_RATE);

    type->lpVtbl->SetUINT32(type, &MF_MT_AUDIO_NUM_CHANNELS,
                            (UINT32)MANO_AUDIO_CHANNELS);

    type->lpVtbl->SetUINT32(type, &MF_MT_AUDIO_AVG_BYTES_PER_SECOND,
                            AUDIO_AAC_BYTES_PER_SECOND);

    type->lpVtbl->SetUINT32(type, &MF_MT_AAC_PAYLOAD_TYPE, 0U);

    type->lpVtbl->SetUINT32(type, &MF_MT_AAC_AUDIO_PROFILE_LEVEL_INDICATION,
                            AUDIO_AAC_PROFILE_LEVEL);

    return MANO_OK;
}

mano_status_t
mano_mf_media_type_create_audio_input(mano_mf_media_type_t *media_type) {
    if (media_type == NULL || create_type(media_type) != MANO_OK) {
        return MANO_ERR_IO;
    }

    IMFMediaType *const type = media_type->type;

    const UINT32 bytes_per_second =
        (UINT32)MANO_AUDIO_RATE * (UINT32)MANO_AUDIO_BYTES_PER_FRAME;

    type->lpVtbl->SetGUID(type, &MF_MT_MAJOR_TYPE, &MFMediaType_Audio);
    type->lpVtbl->SetGUID(type, &MF_MT_SUBTYPE, &MFAudioFormat_PCM);

    type->lpVtbl->SetUINT32(type, &MF_MT_AUDIO_BITS_PER_SAMPLE,
                            AUDIO_BITS_PER_SAMPLE);

    type->lpVtbl->SetUINT32(type, &MF_MT_AUDIO_SAMPLES_PER_SECOND,
                            (UINT32)MANO_AUDIO_RATE);

    type->lpVtbl->SetUINT32(type, &MF_MT_AUDIO_NUM_CHANNELS,
                            (UINT32)MANO_AUDIO_CHANNELS);

    type->lpVtbl->SetUINT32(type, &MF_MT_AUDIO_BLOCK_ALIGNMENT,
                            (UINT32)MANO_AUDIO_BYTES_PER_FRAME);

    type->lpVtbl->SetUINT32(type, &MF_MT_AUDIO_AVG_BYTES_PER_SECOND,
                            bytes_per_second);

    return MANO_OK;
}

mano_status_t mano_mf_media_type_set_uint32(mano_mf_media_type_t *media_type,
                                            const GUID *key, UINT32 value) {
    if (media_type == NULL || media_type->type == NULL || key == NULL) {
        return MANO_ERR_INVALID;
    }

    return SUCCEEDED(media_type->type->lpVtbl->SetUINT32(media_type->type, key,
                                                         value))
               ? MANO_OK
               : MANO_ERR_IO;
}

IMFMediaType *mano_mf_media_type_get(const mano_mf_media_type_t *media_type) {
    return media_type != NULL ? media_type->type : NULL;
}

#else

// Media Foundation only exists on Windows; the declaration keeps this
// translation unit non-empty elsewhere.
extern int mano_mf_media_type_stub;

#endif
