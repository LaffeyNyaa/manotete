#include "manotete/game/video/soundtrack_mixer.h"

#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/media/audio.h"
#include "manotete/engine/media/audio_codec.h"
#include "manotete/engine/media/audio_pcm.h"
#include "manotete/engine/media/clip.h"
#include "manotete/engine/media/stereo_clip.h"
#include "manotete/engine/media/voice_reverb.h"
#include "manotete/game/play/room_runtime.h"

struct mano_video_soundtrack_mixer {
    size_t next_line;
    size_t sample;

    mano_clip_t *voice_clip;
    mano_wall_filter_t voice_filter;
    mano_reverb_send_t voice_mode;
    double voice_position;
    double voice_step;
    bool voice_active;

    mano_stereo_clip_t *music_clip;
    char *music_path;
    float music_gain;
    size_t music_position;
    bool music_active;
};

mano_video_soundtrack_mixer_t *mano_video_soundtrack_mixer_create(void) {
    mano_video_soundtrack_mixer_t *mixer = calloc(1U, sizeof(*mixer));

    if (mixer == NULL) {
        return NULL;
    }

    mixer->voice_mode = MANO_REVERB_SEND_DRY;
    mixer->voice_step = 1.0;
    return mixer;
}

void mano_video_soundtrack_mixer_destroy(mano_video_soundtrack_mixer_t *mixer) {
    if (mixer == NULL) {
        return;
    }

    mano_clip_destroy(mixer->voice_clip);
    mano_stereo_clip_destroy(mixer->music_clip);
    free(mixer->music_path);
    free(mixer);
}

static void reset_voice(mano_video_soundtrack_mixer_t *mixer) {
    mano_clip_destroy(mixer->voice_clip);
    mixer->voice_clip = NULL;
    mixer->voice_filter = (mano_wall_filter_t){0.0F};
    mixer->voice_mode = MANO_REVERB_SEND_DRY;
    mixer->voice_position = 0.0;
    mixer->voice_step = 1.0;
    mixer->voice_active = false;
}

static void reset_music(mano_video_soundtrack_mixer_t *mixer) {
    mano_stereo_clip_destroy(mixer->music_clip);
    mixer->music_clip = NULL;
    mixer->music_gain = 0.0F;
    mixer->music_position = 0U;
    mixer->music_active = false;
}

static mano_status_t start_line(mano_video_soundtrack_mixer_t *mixer,
                                const mano_video_export_plan_t *plan,
                                size_t index) {
    const mano_video_export_line_t *line = &plan->lines.items[index];

    reset_voice(mixer);

    if (line->voice_path != NULL && line->voice_path[0] != '\0') {
        const mano_clip_result_t decoded =
            mano_audio_decode(line->voice_path, strlen(line->voice_path));

        if (decoded.status != MANO_OK || decoded.value == NULL ||
            mano_clip_sample_rate(decoded.value) <= 0) {
            mano_clip_destroy(decoded.value);
            return MANO_ERR_IO;
        }

        mixer->voice_clip = decoded.value;
        mixer->voice_active = mano_clip_sample_count(decoded.value) > 0U;

        mixer->voice_step = (double)mano_clip_sample_rate(decoded.value) /
                            (double)MANO_VIDEO_EXPORT_AUDIO_RATE;

        mixer->voice_mode = line->indoor_echo && line->has_scene
                                ? MANO_REVERB_SEND_INDOOR
                                : MANO_REVERB_SEND_DRY;
    }

    const char *music_path = line->music_path != NULL ? line->music_path : "";

    if (strcmp(music_path,
               mixer->music_path != NULL ? mixer->music_path : "") != 0) {
        reset_music(mixer);
        free(mixer->music_path);
        mixer->music_path = NULL;

        if (music_path[0] != '\0') {
            (void)mano_play_set_text(&mixer->music_path, music_path,
                                     strlen(music_path));

            const mano_stereo_clip_result_t clip =
                mano_audio_codec_decode_music_stereo(
                    music_path, strlen(music_path),
                    MANO_VIDEO_EXPORT_AUDIO_RATE);

            if (clip.status != MANO_OK || clip.value == NULL) {
                mano_stereo_clip_destroy(clip.value);
                return MANO_ERR_IO;
            }

            mixer->music_clip = clip.value;

            mixer->music_gain = mano_audio_pcm_music_playback_gain(
                line->music_gain, plan->music_volume);

            mixer->music_active = mano_stereo_clip_frame_count(clip.value) > 0U;
        }
    }

    return MANO_OK;
}

mano_status_t mano_video_soundtrack_mixer_start_due_lines(
    mano_video_soundtrack_mixer_t *mixer, const mano_video_export_plan_t *plan,
    const mano_video_export_timeline_t *timeline, size_t frames_per_video_frame,
    size_t frame) {
    if (mixer == NULL || plan == NULL || timeline == NULL) {
        return MANO_ERR_INVALID;
    }

    while (mixer->next_line < timeline->lines.count) {
        const size_t start_frame =
            (size_t)timeline->lines.items[mixer->next_line].start_frame;

        if (start_frame * frames_per_video_frame > frame) {
            break;
        }

        const mano_status_t status = start_line(
            mixer, plan, timeline->lines.items[mixer->next_line].index);

        if (status != MANO_OK) {
            return status;
        }

        ++mixer->next_line;
    }

    return MANO_OK;
}

void mano_video_soundtrack_mixer_mix_voice(mano_video_soundtrack_mixer_t *mixer,
                                           const mano_voice_gains_t *gains,
                                           const mano_voice_reverb_t *reverb,
                                           const mano_stereo_frame_t *levels) {
    if (mixer == NULL || !mixer->voice_active || mixer->voice_clip == NULL ||
        gains == NULL || reverb == NULL || levels == NULL) {
        return;
    }

    const float *samples = mano_clip_const_samples(mixer->voice_clip);
    const size_t count = mano_clip_sample_count(mixer->voice_clip);
    const size_t source = (size_t)mixer->voice_position;

    if (samples == NULL || count <= source) {
        mixer->voice_active = false;
        return;
    }

    const float first = samples[source];
    const float second = source + 1U < count ? samples[source + 1U] : first;
    const float fraction = (float)(mixer->voice_position - (double)source);
    const float value = first + ((second - first) * fraction);
    const float mono_gain = 0.5F * (gains->left + gains->right);

    const float mixed = mano_voice_reverb_send(reverb, value, mixer->voice_mode,
                                               &mixer->voice_filter, mono_gain);

    *levels->left += mixed * gains->left;
    *levels->right += mixed * gains->right;
    mixer->voice_position += mixer->voice_step;
}

void mano_video_soundtrack_mixer_mix_music(mano_video_soundtrack_mixer_t *mixer,
                                           const mano_stereo_frame_t *levels) {
    if (mixer == NULL || !mixer->music_active || mixer->music_clip == NULL ||
        levels == NULL) {
        return;
    }

    const float *samples = mano_stereo_clip_const_samples(mixer->music_clip);
    const size_t frames = mano_stereo_clip_frame_count(mixer->music_clip);

    if (samples == NULL || frames == 0U) {
        mixer->music_active = false;
        return;
    }

    *levels->left += samples[mixer->music_position * 2U] * mixer->music_gain;

    *levels->right +=
        samples[(mixer->music_position * 2U) + 1U] * mixer->music_gain;

    ++mixer->music_position;

    if (mixer->music_position >= frames) {
        mixer->music_position = 0U;
    }
}

size_t
mano_video_soundtrack_mixer_sample(const mano_video_soundtrack_mixer_t *mixer) {
    return mixer != NULL ? mixer->sample : 0U;
}

void mano_video_soundtrack_mixer_advance(mano_video_soundtrack_mixer_t *mixer,
                                         size_t frames) {
    if (mixer != NULL) {
        mixer->sample += frames;
    }
}
