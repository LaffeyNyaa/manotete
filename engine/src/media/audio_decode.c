#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/media/audio.h"
#include "manotete/engine/media/audio_codec.h"
#include "manotete/engine/media/audio_format.h"
#include "manotete/engine/media/audio_pcm.h"
#include "manotete/engine/media/audio_result_types.h"
#include "manotete/engine/media/clip.h"
#include "manotete/engine/media/stereo_clip.h"
#include "manotete/engine/media/wav_decoder.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/file_io.h"

static mano_clip_result_t audio_decode_wav(const char *path, size_t path_size,
                                           int sample_rate) {
    mano_clip_result_t result = {MANO_OK, NULL};

    const mano_bytes_result_t data = mano_file_io_read(path, path_size);

    if (data.status != MANO_OK) {
        result.status = data.status;
        return result;
    }

    mano_clip_t *clip = NULL;

    const mano_status_t decoded =
        mano_wav_decoder_decode(data.data, data.size, &clip);

    free(data.data);

    if (decoded != MANO_OK) {
        result.status = decoded;
        return result;
    }

    if (sample_rate > 0 && mano_clip_sample_rate(clip) != sample_rate) {
        const mano_status_t resampled =
            mano_clip_resample_to(clip, sample_rate);

        if (resampled != MANO_OK) {
            mano_clip_destroy(clip);
            result.status = resampled;
            return result;
        }
    }

    result.value = clip;
    return result;
}

static mano_clip_result_t audio_decode_ogg(const char *path, size_t path_size,
                                           int sample_rate) {
    mano_clip_result_t result = {MANO_OK, NULL};

    const mano_stereo_clip_result_t stereo =
        mano_audio_decode_ogg_stereo(path, path_size, sample_rate);

    if (stereo.status != MANO_OK || stereo.value == NULL) {
        result.status = stereo.status;
        return result;
    }

    const size_t count = mano_stereo_clip_sample_count(stereo.value);
    const int rate = mano_stereo_clip_sample_rate(stereo.value);
    const size_t frames = count / 2U;

    float *mono = NULL;

    if (frames > 0U) {
        if (frames > (SIZE_MAX / sizeof(float))) {
            mano_stereo_clip_destroy(stereo.value);
            result.status = MANO_ERR_RANGE;
            return result;
        }

        mono = malloc(frames * sizeof(float));

        if (mono == NULL) {
            mano_stereo_clip_destroy(stereo.value);
            result.status = MANO_ERR_ALLOC;
            return result;
        }

        mano_audio_pcm_downmix_stereo(
            mano_stereo_clip_const_samples(stereo.value), count, mono);
    }

    mano_stereo_clip_destroy(stereo.value);

    mano_clip_t *clip = NULL;

    const mano_status_t created =
        mano_clip_create_copy(mono, frames, rate, &clip);

    free(mono);

    if (created != MANO_OK) {
        result.status = created;
        return result;
    }

    result.value = clip;
    return result;
}

mano_clip_result_t mano_audio_decode(const char *path, size_t path_size) {
    return mano_audio_decode_at(path, path_size, 0);
}

mano_clip_result_t mano_audio_decode_at(const char *path, size_t path_size,
                                        int sample_rate) {
    const mano_audio_format_t format =
        mano_audio_format_probe_detect(path, path_size);

    switch (format) {
    case MANO_AUDIO_FORMAT_MP3:
        return mano_audio_codec_decode_mp3(path, path_size, sample_rate);

    case MANO_AUDIO_FORMAT_OGG:
        return audio_decode_ogg(path, path_size, sample_rate);

    case MANO_AUDIO_FORMAT_WAV:
        return audio_decode_wav(path, path_size, sample_rate);

    case MANO_AUDIO_FORMAT_UNKNOWN:
    default:
        // A container the prefix could not name still decodes when the
        // extension says MP3; every other unknown file is tried as a WAV.
        if (mano_file_has_extension(path, path_size, "mp3", 3U)) {
            return mano_audio_codec_decode_mp3(path, path_size, sample_rate);
        }

        return audio_decode_wav(path, path_size, sample_rate);
    }
}

mano_stereo_clip_result_t
mano_audio_codec_decode_music_stereo(const char *path, size_t path_size,
                                     int sample_rate) {
    const mano_audio_format_t format =
        mano_audio_format_probe_detect(path, path_size);

    if (format == MANO_AUDIO_FORMAT_OGG) {
        return mano_audio_decode_ogg_stereo(path, path_size, sample_rate);
    }

    if (format == MANO_AUDIO_FORMAT_MP3) {
        return mano_audio_decode_mp3_stereo(path, path_size, sample_rate);
    }

    const mano_stereo_clip_result_t result = {MANO_ERR_UNSUPPORTED, NULL};

    return result;
}
