#include "manotete/game/video/soundtrack_renderer.h"

#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/engine/media/audio.h"
#include "manotete/engine/media/voice_reverb.h"
#include "manotete/game/play/room_runtime.h"
#include "manotete/game/play/voice_rules.h"
#include "manotete/game/video/soundtrack_mixer.h"
#include "manotete/game/video/timeline.h"

#define BLOCK_FRAMES 4800U
#define PCM_SCALE 32767.0F
#define DECODE_PROGRESS_SHARE 0.30F

struct mano_video_soundtrack_renderer {
    mano_video_export_plan_t plan;
    SDL_IOStream *output;
    bool write_failed;
    _Atomic float *progress;
};

static float clamp_float(float value, float low, float high) {
    if (value < low) {
        return low;
    }

    if (value > high) {
        return high;
    }

    return value;
}

static void quantize_block(const float *mix, int16_t *pcm,
                           size_t block_samples) {
    for (size_t i = 0; i < block_samples; ++i) {
        pcm[i] = (int16_t)lroundf(clamp_float(mix[i], -1.0F, 1.0F) * PCM_SCALE);
    }
}

static void write_block(SDL_IOStream *output, const int16_t *pcm,
                        size_t block_samples, const char *pcm_path,
                        bool *write_failed) {
    const size_t bytes = block_samples * sizeof(int16_t);

    if (SDL_WriteIO(output, pcm, bytes) == bytes) {
        return;
    }

    *write_failed = true;

    SDL_SetError("cannot write export audio: %s",
                 pcm_path != NULL ? pcm_path : "");
}

static void set_result_error(mano_video_audio_result_t *result,
                             const char *message) {
    free(result->error);
    result->error = NULL;

    (void)mano_play_set_text(&result->error, message,
                             message != NULL ? strlen(message) : 0U);
}

static bool measure_voice_durations(const mano_video_export_plan_t *plan,
                                    double *voice_seconds,
                                    mano_video_audio_result_t *result,
                                    const _Atomic bool *cancel) {
    size_t voices_to_decode = 0U;

    for (size_t i = 0; i < plan->lines.count; ++i) {
        const char *path = plan->lines.items[i].voice_path;

        if (path != NULL && path[0] != '\0') {
            ++voices_to_decode;
        }
    }

    if (voices_to_decode == 0U) {
        return true;
    }

    size_t decoded_voices = 0U;

    for (size_t i = 0; i < plan->lines.count; ++i) {
        if (cancel != NULL &&
            atomic_load_explicit(cancel, memory_order_relaxed)) {
            result->cancelled = true;
            result->ok = false;
            return false;
        }

        const char *path = plan->lines.items[i].voice_path;

        if (path == NULL || path[0] == '\0') {
            continue;
        }

        const mano_clip_result_t decoded =
            mano_audio_decode(path, strlen(path));

        if (decoded.status != MANO_OK || decoded.value == NULL ||
            mano_clip_sample_rate(decoded.value) <= 0) {
            mano_clip_destroy(decoded.value);
            set_result_error(result, "cannot decode voice");
            return false;
        }

        voice_seconds[i] = (double)mano_clip_frame_count(decoded.value) /
                           (double)mano_clip_sample_rate(decoded.value);

        mano_clip_destroy(decoded.value);
        ++decoded_voices;

        atomic_store_explicit(&result->progress,
                              DECODE_PROGRESS_SHARE * (float)decoded_voices /
                                  (float)voices_to_decode,
                              memory_order_relaxed);
    }

    return true;
}

mano_video_soundtrack_renderer_t *
mano_video_soundtrack_renderer_create(const mano_video_export_plan_t *plan,
                                      _Atomic float *progress) {
    if (plan == NULL || progress == NULL) {
        return NULL;
    }

    mano_video_soundtrack_renderer_t *renderer = calloc(1U, sizeof(*renderer));

    if (renderer == NULL) {
        return NULL;
    }

    if (mano_video_export_plan_copy(&renderer->plan, plan) != MANO_OK) {
        free(renderer);
        return NULL;
    }

    renderer->progress = progress;
    return renderer;
}

void mano_video_soundtrack_renderer_destroy(
    mano_video_soundtrack_renderer_t *renderer) {
    if (renderer == NULL) {
        return;
    }

    if (renderer->output != NULL) {
        SDL_CloseIO(renderer->output);
    }

    mano_video_export_plan_destroy(&renderer->plan);
    free(renderer);
}

bool mano_video_soundtrack_renderer_open(
    mano_video_soundtrack_renderer_t *renderer) {
    if (renderer == NULL || renderer->plan.pcm_path == NULL) {
        return false;
    }

    renderer->output = SDL_IOFromFile(renderer->plan.pcm_path, "wb");
    return renderer->output != NULL;
}

mano_status_t mano_video_soundtrack_renderer_mix(
    mano_video_soundtrack_renderer_t *renderer,
    const mano_video_export_timeline_t *timeline, float progress_base,
    const _Atomic bool *cancel, mano_video_audio_result_t *result) {
    if (renderer == NULL || timeline == NULL || result == NULL ||
        renderer->output == NULL) {
        return MANO_ERR_INVALID;
    }

    const size_t frames_per_video_frame =
        (size_t)(MANO_VIDEO_EXPORT_AUDIO_RATE / renderer->plan.frame_rate);

    const size_t total_frames =
        (size_t)timeline->frame_count * frames_per_video_frame;

    const mano_voice_gains_t gains =
        mano_play_compute_voice_gains((const float[3]){0.0F, 0.0F, 0.0F},
                                      &(mano_voice_listener_t){
                                          .position = {0.0F, 0.0F, 0.0F},
                                          .yaw = 0.0F,
                                          .context = 0ULL,
                                      },
                                      renderer->plan.voice_volume);

    mano_voice_reverb_t *reverb = NULL;

    if (mano_voice_reverb_create(&reverb) != MANO_OK) {
        return MANO_ERR_ALLOC;
    }

    float *mix = calloc(BLOCK_FRAMES * 2U, sizeof(float));
    int16_t *pcm = calloc(BLOCK_FRAMES * 2U, sizeof(int16_t));
    mano_video_soundtrack_mixer_t *mixer = mano_video_soundtrack_mixer_create();

    if (mix == NULL || pcm == NULL || mixer == NULL) {
        free(mix);
        free(pcm);
        mano_video_soundtrack_mixer_destroy(mixer);
        mano_voice_reverb_destroy(reverb);
        return MANO_ERR_ALLOC;
    }

    mano_status_t status = MANO_OK;

    while (mano_video_soundtrack_mixer_sample(mixer) < total_frames) {
        if (cancel != NULL &&
            atomic_load_explicit(cancel, memory_order_relaxed)) {
            result->cancelled = true;
            result->ok = false;
            status = MANO_OK;
            break;
        }

        const size_t mixed = mano_video_soundtrack_mixer_sample(mixer);

        const size_t block_frames = BLOCK_FRAMES < total_frames - mixed
                                        ? BLOCK_FRAMES
                                        : total_frames - mixed;

        const size_t block_samples = block_frames * 2U;
        memset(mix, 0, block_samples * sizeof(float));

        for (size_t offset = 0; offset < block_frames; ++offset) {
            const size_t index = mixed + offset;

            if (mano_video_soundtrack_mixer_start_due_lines(
                    mixer, &renderer->plan, timeline, frames_per_video_frame,
                    index) != MANO_OK) {
                status = MANO_ERR_IO;
                set_result_error(result, "cannot decode export audio");
                break;
            }

            float left = 0.0F;
            float right = 0.0F;
            mano_stereo_frame_t levels = {&left, &right};

            mano_video_soundtrack_mixer_mix_voice(mixer, &gains, reverb,
                                                  &levels);

            mano_video_soundtrack_mixer_mix_music(mixer, &levels);
            mano_voice_reverb_frame(reverb, levels);

            mix[offset * 2U] = left;
            mix[(offset * 2U) + 1U] = right;
        }

        if (status != MANO_OK) {
            break;
        }

        quantize_block(mix, pcm, block_samples);

        write_block(renderer->output, pcm, block_samples,
                    renderer->plan.pcm_path, &renderer->write_failed);

        if (renderer->write_failed) {
            result->write_failed = true;
            status = MANO_ERR_IO;
            set_result_error(result, "cannot write export audio");
            break;
        }

        mano_video_soundtrack_mixer_advance(mixer, block_frames);

        const float fraction =
            total_frames != 0U
                ? (float)mano_video_soundtrack_mixer_sample(mixer) /
                      (float)total_frames
                : 1.0F;

        atomic_store_explicit(renderer->progress,
                              progress_base +
                                  ((1.0F - progress_base) * fraction),
                              memory_order_relaxed);
    }

    free(mix);
    free(pcm);
    mano_video_soundtrack_mixer_destroy(mixer);
    mano_voice_reverb_destroy(reverb);

    if (status == MANO_OK && !result->cancelled) {
        atomic_store_explicit(renderer->progress, 1.0F, memory_order_relaxed);

        if (!SDL_FlushIO(renderer->output)) {
            result->write_failed = true;
            status = MANO_ERR_IO;
            set_result_error(result, "cannot write export audio");
        } else {
            result->ok = true;
        }
    }

    return status;
}

mano_status_t
mano_video_soundtrack_renderer_render(const mano_video_export_plan_t *plan,
                                      mano_video_audio_result_t *result,
                                      const _Atomic bool *cancel) {
    if (plan == NULL || result == NULL) {
        return MANO_ERR_INVALID;
    }

    mano_video_export_timeline_destroy(&result->timeline);
    free(result->error);
    result->error = NULL;
    result->ok = false;
    result->cancelled = false;
    result->write_failed = false;
    atomic_store_explicit(&result->progress, 0.0F, memory_order_relaxed);

    if (cancel != NULL && atomic_load_explicit(cancel, memory_order_relaxed)) {
        result->cancelled = true;
        return MANO_OK;
    }

    if (plan->frame_rate <= 0 ||
        MANO_VIDEO_EXPORT_AUDIO_RATE % plan->frame_rate != 0) {
        set_result_error(result, "unsupported export frame rate");
        return MANO_ERR_INVALID;
    }

    double *voice_seconds = calloc(
        plan->lines.count == 0U ? 1U : plan->lines.count, sizeof(double));

    if (voice_seconds == NULL) {
        set_result_error(result, "cannot allocate export voice durations");
        return MANO_ERR_ALLOC;
    }

    if (!measure_voice_durations(plan, voice_seconds, result, cancel)) {
        free(voice_seconds);
        return result->cancelled ? MANO_OK : MANO_ERR_IO;
    }

    bool has_voices = false;

    for (size_t i = 0; i < plan->lines.count; ++i) {
        const char *path = plan->lines.items[i].voice_path;

        if (path != NULL && path[0] != '\0') {
            has_voices = true;
            break;
        }
    }

    const float progress_base = has_voices ? DECODE_PROGRESS_SHARE : 0.0F;

    const mano_video_export_timeline_t timeline =
        mano_video_build_export_timeline(plan, voice_seconds,
                                         plan->lines.count);

    free(voice_seconds);

    if (mano_video_export_timeline_copy(&result->timeline, &timeline) !=
        MANO_OK) {
        mano_video_export_timeline_destroy(
            (mano_video_export_timeline_t *)&timeline);

        set_result_error(result, "cannot allocate export timeline");
        return MANO_ERR_ALLOC;
    }

    mano_video_export_timeline_destroy(
        (mano_video_export_timeline_t *)&timeline);

    mano_video_soundtrack_renderer_t *streaming =
        mano_video_soundtrack_renderer_create(plan, &result->progress);

    if (streaming == NULL) {
        set_result_error(result, "cannot allocate export renderer");
        return MANO_ERR_ALLOC;
    }

    if (!mano_video_soundtrack_renderer_open(streaming)) {
        result->write_failed = true;
        set_result_error(result, "cannot open export audio");
        mano_video_soundtrack_renderer_destroy(streaming);
        return MANO_ERR_IO;
    }

    const mano_status_t status = mano_video_soundtrack_renderer_mix(
        streaming, &result->timeline, progress_base, cancel, result);

    mano_video_soundtrack_renderer_destroy(streaming);
    return status;
}
