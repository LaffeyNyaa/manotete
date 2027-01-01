#include "manotete/game/editor/import_conversion.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/media/audio.h"
#include "manotete/engine/media/audio_codec.h"
#include "manotete/engine/media/audio_format.h"
#include "manotete/engine/media/audio_normalize.h"
#include "manotete/engine/media/audio_result_types.h"
#include "manotete/engine/media/clip.h"
#include "manotete/engine/media/image.h"
#include "manotete/engine/media/stereo_clip.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/game/data/text.h"
#include "manotete/game/editor/editor.h"

#include "locales_embedded.h"

#define MANO_IMPORT_SPRITE_EDGE 1920
#define MANO_IMPORT_THUMBNAIL_EDGE 640
#define MANO_IMPORT_MIN_SECONDS 5.0
#define MANO_IMPORT_MAX_SECONDS 60.0
#define MANO_IMPORT_MIN_RATE 16000
#define MANO_IMPORT_QUALITY 90.0F

typedef struct mano_import_voice_rules {
    bool check_size;
    bool check_duration;
    bool check_rate;
} mano_import_voice_rules_t;

static void mano_import_fail(const mano_import_job_t *job, const char *key) {
    (void)mano_text_assign(&job->failure, key, strlen(key));
}

static bool mano_import_commit(const char *staged, size_t staged_size,
                               const char *target, size_t target_size) {
    const mano_file_path_pair_t pair = {
        .source = staged,
        .source_size = staged_size,
        .destination = target,
        .destination_size = target_size,
    };

    if (mano_file_io_rename(&pair) == MANO_OK) {
        return true;
    }

    (void)mano_file_io_remove_quiet(staged, staged_size);

    return false;
}

static void mano_import_image(mano_import_job_t *job) {
    mano_image_t *image = NULL;

    if (mano_image_load(job->source,
                        job->source != NULL ? strlen(job->source) : 0U,
                        &image) != MANO_OK) {
        mano_import_fail(job, mano_i18n_embedded_key_errImportFailed);
        return;
    }

    if (job->kind == MANO_DIALOG_KIND_MAP_THUMBNAIL) {
        if (mano_image_width(image) != mano_image_height(image) ||
            mano_image_width(image) > MANO_IMPORT_THUMBNAIL_EDGE) {
            (void)mano_image_scale_to_square(image, MANO_IMPORT_THUMBNAIL_EDGE);
        }
    } else {
        (void)mano_image_scale_to_fit(image, MANO_IMPORT_SPRITE_EDGE);
    }

    const size_t target_size = job->target != NULL ? strlen(job->target) : 0U;

    const mano_text_result_t staged =
        mano_file_temp_path(job->target, target_size);

    if (staged.status != MANO_OK ||
        mano_image_save_webp(image, staged.text, strlen(staged.text),
                             MANO_IMPORT_QUALITY) != MANO_OK ||
        !mano_import_commit(staged.text, strlen(staged.text), job->target,
                            target_size)) {
        if (staged.status == MANO_OK) {
            (void)mano_file_io_remove_quiet(staged.text, strlen(staged.text));
        }

        free(staged.text);
        mano_image_destroy(image);
        mano_import_fail(job, mano_i18n_embedded_key_errSaveFailed);
        return;
    }

    free(staged.text);
    mano_image_destroy(image);
    job->ok = true;
}

static void mano_import_encode_voice(mano_import_job_t *job,
                                     const mano_clip_t *clip,
                                     const mano_import_voice_rules_t *rules) {
    const int sample_rate = mano_clip_sample_rate(clip);

    const double duration =
        (double)mano_clip_frame_count(clip) / (double)sample_rate;

    float *samples = mano_clip_samples(clip);
    const size_t sample_count = mano_clip_sample_count(clip);

    if (samples != NULL) {
        mano_voice_normalizer_normalize_clip(samples, sample_count);
    }

    const size_t target_size = job->target != NULL ? strlen(job->target) : 0U;

    const mano_text_result_t staged =
        mano_file_temp_path(job->target, target_size);

    const char *reason = NULL;

    if (staged.status != MANO_OK) {
        mano_import_fail(job, mano_i18n_embedded_key_errSaveFailed);
        return;
    }

    const mano_mono_pcm_t source = {
        .samples = samples,
        .sample_count = sample_count,
        .sample_rate = sample_rate,
    };

    if (mano_audio_encode_ogg_mono(staged.text, strlen(staged.text), &source,
                                   1U) != MANO_OK) {
        (void)mano_file_io_remove_quiet(staged.text, strlen(staged.text));
        free(staged.text);
        mano_import_fail(job, mano_i18n_embedded_key_errSaveFailed);
        return;
    }

    uint64_t size = 0U;

    if (mano_file_io_size(staged.text, strlen(staged.text), &size) != MANO_OK ||
        size == 0U) {
        reason = mano_i18n_embedded_key_errSaveFailed;
    } else if (rules->check_size && size > MANO_EDITOR_MAX_VOICE_BYTES) {
        reason = mano_i18n_embedded_key_errVoiceTooLarge;
    } else if (rules->check_duration && duration < MANO_IMPORT_MIN_SECONDS) {
        reason = mano_i18n_embedded_key_errVoiceTooShort;
    } else if (rules->check_duration && duration > MANO_IMPORT_MAX_SECONDS) {
        reason = mano_i18n_embedded_key_errVoiceTooLong;
    } else if (rules->check_rate && sample_rate < MANO_IMPORT_MIN_RATE) {
        reason = mano_i18n_embedded_key_errSampleRateLow;
    }

    if (reason != NULL) {
        (void)mano_file_io_remove_quiet(staged.text, strlen(staged.text));
        free(staged.text);
        mano_import_fail(job, reason);
        return;
    }

    if (!mano_import_commit(staged.text, strlen(staged.text), job->target,
                            target_size)) {
        free(staged.text);
        mano_import_fail(job, mano_i18n_embedded_key_errSaveFailed);
        return;
    }

    free(staged.text);
    job->ok = true;
}

static bool mano_import_decode_voice(const mano_import_job_t *job,
                                     mano_clip_t **out) {
    *out = NULL;

    const mano_clip_result_t decoded = mano_audio_decode(
        job->source, job->source != NULL ? strlen(job->source) : 0U);

    if (decoded.status != MANO_OK || decoded.value == NULL ||
        mano_clip_sample_count(decoded.value) == 0U ||
        mano_clip_sample_rate(decoded.value) <= 0) {
        mano_clip_destroy(decoded.value);
        return false;
    }

    *out = decoded.value;

    return true;
}

static void mano_import_voice(const mano_import_job_t *job) {
    mano_clip_t *clip = NULL;

    if (!mano_import_decode_voice(job, &clip)) {
        mano_import_fail(job, mano_i18n_embedded_key_errVoiceUnreadable);
        return;
    }

    const mano_import_voice_rules_t rules = {true, true, true};
    mano_import_encode_voice(job, clip, &rules);
    mano_clip_destroy(clip);
}

static void mano_import_voice_custom(const mano_import_job_t *job) {
    const bool preset_voice =
        job->kind == MANO_DIALOG_KIND_CHARACTER_PRESET_VOICE;

    mano_clip_t *clip = NULL;

    if (!mano_import_decode_voice(job, &clip)) {
        mano_import_fail(job, mano_i18n_embedded_key_errVoiceUnreadable);
        return;
    }

    if (preset_voice && mano_clip_sample_rate(clip) < MANO_IMPORT_MIN_RATE) {
        mano_clip_destroy(clip);
        mano_import_fail(job, mano_i18n_embedded_key_errSampleRateLow);
        return;
    }

    const mano_import_voice_rules_t rules = {preset_voice, false, false};
    mano_import_encode_voice(job, clip, &rules);
    mano_clip_destroy(clip);
}

static void mano_import_music(mano_import_job_t *job) {
    const size_t source_size = job->source != NULL ? strlen(job->source) : 0U;

    const mano_audio_format_t format =
        mano_audio_format_probe_detect(job->source, source_size);

    if (format != MANO_AUDIO_FORMAT_OGG && format != MANO_AUDIO_FORMAT_MP3) {
        mano_import_fail(job, mano_i18n_embedded_key_errMusicSpec);
        return;
    }

    uint64_t file_size = 0U;

    if (mano_file_io_size(job->source, source_size, &file_size) != MANO_OK ||
        file_size == 0U) {
        mano_import_fail(job, mano_i18n_embedded_key_errMusicSpec);
        return;
    }

    const size_t target_size = job->target != NULL ? strlen(job->target) : 0U;

    const mano_text_result_t staged =
        mano_file_temp_path(job->target, target_size);

    if (staged.status != MANO_OK) {
        mano_import_fail(job, mano_i18n_embedded_key_errSaveFailed);
        return;
    }

    const mano_stereo_clip_result_t decoded =
        mano_audio_codec_decode_music_stereo(job->source, source_size, 0);

    if (decoded.status != MANO_OK || decoded.value == NULL ||
        mano_stereo_clip_sample_count(decoded.value) == 0U ||
        mano_stereo_clip_sample_rate(decoded.value) <= 0) {
        mano_stereo_clip_destroy(decoded.value);
        free(staged.text);
        mano_import_fail(job, mano_i18n_embedded_key_errMusicSpec);
        return;
    }

    mano_voice_normalizer_normalize_clip(
        mano_stereo_clip_samples(decoded.value),
        mano_stereo_clip_sample_count(decoded.value));

    if (mano_audio_encode_ogg(staged.text, strlen(staged.text), decoded.value,
                              1U) != MANO_OK) {
        (void)mano_file_io_remove_quiet(staged.text, strlen(staged.text));
        free(staged.text);
        mano_stereo_clip_destroy(decoded.value);
        mano_import_fail(job, mano_i18n_embedded_key_errSaveFailed);
        return;
    }

    mano_stereo_clip_destroy(decoded.value);
    job->gain = 1.0F;

    if (!mano_import_commit(staged.text, strlen(staged.text), job->target,
                            target_size)) {
        free(staged.text);
        mano_import_fail(job, mano_i18n_embedded_key_errSaveFailed);
        return;
    }

    free(staged.text);
    job->ok = true;
}

void mano_import_conversion_run(mano_import_job_t *job) {
    if (job == NULL) {
        return;
    }

    job->ok = false;
    (void)mano_text_assign(&job->failure, NULL, 0U);

    if (job->kind == MANO_DIALOG_KIND_CHARACTER_VOICE) {
        mano_import_voice(job);
    } else if (job->kind == MANO_DIALOG_KIND_SCRIPT_VOICE ||
               job->kind == MANO_DIALOG_KIND_CHARACTER_PRESET_VOICE) {
        mano_import_voice_custom(job);
    } else if (job->kind == MANO_DIALOG_KIND_MAP_MUSIC) {
        mano_import_music(job);
    } else {
        mano_import_image(job);
    }
}
