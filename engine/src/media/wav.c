#include "manotete/engine/media/wav.h"

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#include "manotete/engine/core/bytes.h"
#include "manotete/engine/core/status.h"

// Byte layout of the canonical 16-bit mono PCM WAV header.
#define MANO_WAV_HEADER_SIZE 44U
#define MANO_WAV_PCM_FORMAT 1U
#define MANO_WAV_CHANNELS 1U
#define MANO_WAV_BITS_PER_SAMPLE 16U
#define MANO_WAV_BLOCK_ALIGN 2U
#define MANO_WAV_PEAK 32767.0F

static void put_tag(uint8_t *out, char first, char second, char third,
                    char fourth) {
    out[0] = (uint8_t)first;
    out[1] = (uint8_t)second;
    out[2] = (uint8_t)third;
    out[3] = (uint8_t)fourth;
}

static uint16_t encode_mono16(float sample) {
    float value = sample;

    if (value < -1.0F) {
        value = -1.0F;
    }

    if (value > 1.0F) {
        value = 1.0F;
    }

    return (uint16_t)(int16_t)(value * MANO_WAV_PEAK);
}

mano_bytes_result_t mano_wav_encode_mono16(const float *samples,
                                           size_t sample_count,
                                           int sample_rate) {
    mano_bytes_result_t result = {MANO_ERR_INVALID, NULL, 0U};

    if (samples == NULL || sample_rate < 0) {
        return result;
    }

    // The RIFF data size is a 32-bit even count of bytes, so a sample count
    // that would not fit both the field and the padded size is refused.
    if (sample_count > ((size_t)UINT32_MAX - 36U) / 2U) {
        result.status = MANO_ERR_RANGE;
        return result;
    }

    const uint32_t data_size = (uint32_t)(sample_count * 2U);
    const uint32_t padded_size = (data_size + 1U) & ~1U;
    const size_t total = MANO_WAV_HEADER_SIZE + (size_t)padded_size;

    uint8_t *bytes = calloc(1U, total);

    if (bytes == NULL) {
        result.status = MANO_ERR_ALLOC;
        return result;
    }

    put_tag(bytes, 'R', 'I', 'F', 'F');
    mano_bytes_put_u32_le(bytes + 4U, 36U + padded_size);
    put_tag(bytes + 8U, 'W', 'A', 'V', 'E');
    put_tag(bytes + 12U, 'f', 'm', 't', ' ');
    mano_bytes_put_u32_le(bytes + 16U, 16U);
    mano_bytes_put_u16_le(bytes + 20U, (uint16_t)MANO_WAV_PCM_FORMAT);
    mano_bytes_put_u16_le(bytes + 22U, (uint16_t)MANO_WAV_CHANNELS);

    const uint32_t rate = (uint32_t)sample_rate;

    mano_bytes_put_u32_le(bytes + 24U, rate);
    mano_bytes_put_u32_le(bytes + 28U, rate * MANO_WAV_BLOCK_ALIGN);
    mano_bytes_put_u16_le(bytes + 32U, (uint16_t)MANO_WAV_BLOCK_ALIGN);
    mano_bytes_put_u16_le(bytes + 34U, (uint16_t)MANO_WAV_BITS_PER_SAMPLE);
    put_tag(bytes + 36U, 'd', 'a', 't', 'a');
    mano_bytes_put_u32_le(bytes + 40U, data_size);

    for (size_t index = 0U; index < sample_count; ++index) {
        const size_t slot = MANO_WAV_HEADER_SIZE + (index * 2U);
        mano_bytes_put_u16_le(bytes + slot, encode_mono16(samples[index]));
    }

    result.status = MANO_OK;
    result.data = bytes;
    result.size = total;
    return result;
}
