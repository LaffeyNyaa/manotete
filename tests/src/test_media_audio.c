#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/media/audio.h"
#include "manotete/engine/media/audio_music.h"
#include "manotete/engine/media/audio_normalize.h"
#include "manotete/engine/media/audio_pcm.h"
#include "manotete/engine/media/byte_buffer.h"
#include "manotete/engine/media/clip.h"
#include "manotete/engine/media/ogg_encoder.h"
#include "manotete/engine/media/wav.h"
#include "manotete/engine/media/wav_decoder.h"
#include "manotete/tests/test_harness.h"

static bool near(float expected, float actual, float tolerance) {
    return fabsf(expected - actual) <= tolerance;
}

static void check_pcm(void) {
    MANO_CHECK(near(1.0F, mano_audio_pcm_gain_from_mean_square(0.0), 1.0e-6F));

    MANO_CHECK(
        near(0.48F, mano_audio_pcm_music_playback_gain(0.8F, 0.6F), 1.0e-6F));

    MANO_CHECK(
        near(0.8F, mano_audio_pcm_music_playback_gain(0.8F, 2.0F), 1.0e-6F));

    const float samples[] = {0.5F, -0.5F, 1.0F, 0.0F};
    float mono[2] = {0.0F, 0.0F};
    mano_audio_pcm_downmix_stereo(samples, 4U, mono);
    MANO_CHECK(near(0.0F, mono[0], 1.0e-6F));
    MANO_CHECK(near(0.5F, mono[1], 1.0e-6F));

    const float left[] = {0.25F, 0.5F};
    const float right[] = {-0.25F, -0.5F};
    float stereo[4] = {0.0F, 0.0F, 0.0F, 0.0F};
    mano_audio_pcm_interleave_stereo(left, right, 2U, stereo);
    MANO_CHECK(near(0.25F, stereo[0], 1.0e-6F));
    MANO_CHECK(near(-0.5F, stereo[3], 1.0e-6F));
}

static void check_normalize(void) {
    const int16_t quiet[] = {1000, -1000, 1000, -1000};

    MANO_CHECK(near(1000.0F / 32767.0F,
                    mano_voice_normalizer_pcm16_rms(quiet, 4U), 1.0e-4F));

    MANO_CHECK(near(0.0F, mano_voice_normalizer_pcm16_rms(NULL, 0U), 1.0e-6F));

    int16_t samples[] = {1000, -1000, 1000, -1000, 1000, -1000};
    const float gain = mano_voice_normalizer_normalize_clip_pcm16(samples, 6U);
    MANO_CHECK(gain > 1.0F);
    MANO_CHECK(samples[0] > 1000);

    mano_voice_loudness_lock_t *lock = NULL;
    MANO_REQUIRE(MANO_OK == mano_voice_loudness_lock_create(&lock));
    MANO_REQUIRE(lock != NULL);
    MANO_CHECK(!mano_voice_loudness_lock_locked(lock));

    MANO_CHECK(
        near(1.0F, mano_voice_loudness_lock_applied_gain(lock), 1.0e-6F));

    int16_t ramp[] = {8000, -8000, 8000, -8000};
    const mano_normalize_params_t params = {48000U, true};
    mano_voice_loudness_lock_accumulate_chunk(lock, ramp, 4U, params);
    MANO_CHECK(mano_voice_loudness_lock_locked(lock));
    mano_voice_normalizer_apply_chunk(lock, ramp, 4U, params);

    MANO_CHECK(fabsf(mano_voice_loudness_lock_applied_gain(lock) -
                     mano_voice_loudness_lock_gain(lock)) < 1.0e-6F);

    mano_voice_loudness_lock_destroy(lock);
}

static void check_wav_and_pcm16(void) {
    const float samples[] = {0.5F, -0.5F, 1.5F};
    const mano_bytes_result_t wav = mano_wav_encode_mono16(samples, 3U, 8000);
    MANO_REQUIRE(wav.status == MANO_OK);
    MANO_CHECK_EQ_UINT(50U, wav.size);
    MANO_CHECK(memcmp(wav.data, "RIFF", 4U) == 0);
    MANO_CHECK(memcmp(wav.data + 8U, "WAVE", 4U) == 0);

    mano_clip_t *clip = NULL;
    MANO_REQUIRE(MANO_OK == mano_wav_decoder_decode(wav.data, wav.size, &clip));
    MANO_REQUIRE(clip != NULL);
    MANO_CHECK_EQ_UINT(3U, mano_clip_sample_count(clip));
    MANO_CHECK_EQ_INT(8000, mano_clip_sample_rate(clip));
    MANO_CHECK(near(0.5F, mano_clip_const_samples(clip)[0], 1.0e-3F));
    MANO_CHECK(near(1.0F, mano_clip_const_samples(clip)[2], 1.0e-3F));
    mano_clip_destroy(clip);
    free(wav.data);

    const int16_t input[] = {16384, -32768, 0};
    const mano_clip_result_t result = mano_audio_from_pcm16(input, 3U, 44100);
    MANO_REQUIRE(result.status == MANO_OK);
    MANO_REQUIRE(result.value != NULL);
    MANO_CHECK(near(0.5F, mano_clip_const_samples(result.value)[0], 1.0e-5F));
    MANO_CHECK(near(-1.0F, mano_clip_const_samples(result.value)[1], 1.0e-5F));
    mano_clip_destroy(result.value);

    int16_t output[2] = {0, 0};
    const float floats[] = {0.25F, -2.0F};
    mano_audio_to_pcm16(floats, 2U, output);
    MANO_CHECK_EQ_INT(8191, output[0]);
    MANO_CHECK_EQ_INT(-32767, output[1]);
}

static void check_music_ring_and_ogg(void) {
    mano_music_ring_t *ring = mano_music_ring_create(4U);
    MANO_REQUIRE(ring != NULL);
    const float frames[] = {1.0F, 2.0F, 3.0F, 4.0F};
    MANO_CHECK_EQ_UINT(2U, mano_music_ring_write(ring, frames, 2U, 0U));
    MANO_CHECK(near(1.0F, mano_music_ring_sample(ring, 0U, 0U), 1.0e-6F));
    MANO_CHECK(near(4.0F, mano_music_ring_sample(ring, 1U, 1U), 1.0e-6F));
    MANO_CHECK(near(0.0F, mano_music_ring_sample(ring, 0U, 2U), 1.0e-6F));
    mano_music_ring_end(ring);
    MANO_CHECK(mano_music_ring_ended(ring));
    mano_music_ring_release(ring);

    mano_ogg_encoder_t *encoder = NULL;
    MANO_REQUIRE(MANO_OK == mano_ogg_encoder_create(48000, 7U, &encoder));
    MANO_REQUIRE(encoder != NULL);
    mano_byte_buffer_t out = {0};
    MANO_CHECK_EQ_INT(MANO_OK, mano_ogg_encoder_write_headers(encoder, &out));
    MANO_CHECK(out.size > 0U);
    MANO_CHECK(out.data != NULL && memcmp(out.data, "OggS", 4U) == 0);
    free(out.data);
    mano_ogg_encoder_destroy(encoder);
}

void mano_tests_media_audio(void) {
    check_pcm();
    check_normalize();
    check_wav_and_pcm16();
    check_music_ring_and_ogg();
}
