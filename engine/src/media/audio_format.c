#include "manotete/engine/media/audio_format.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/file_io.h"

// Bytes read from the front of the file to sniff its container.
#define MANO_AUDIO_FORMAT_SNIFF_BYTES 16U

static bool starts_with(const uint8_t *bytes, size_t size, size_t offset,
                        const char *text, size_t length) {
    if (size < offset + length) {
        return false;
    }

    for (size_t index = 0U; index < length; ++index) {
        if (bytes[offset + index] != (uint8_t)text[index]) {
            return false;
        }
    }

    return true;
}

static mano_audio_format_t extension_format(const char *path,
                                            size_t path_size) {
    if (mano_file_has_extension(path, path_size, "wav", 3U)) {
        return MANO_AUDIO_FORMAT_WAV;
    }

    if (mano_file_has_extension(path, path_size, "mp3", 3U)) {
        return MANO_AUDIO_FORMAT_MP3;
    }

    if (mano_file_has_extension(path, path_size, "ogg", 3U)) {
        return MANO_AUDIO_FORMAT_OGG;
    }

    return MANO_AUDIO_FORMAT_UNKNOWN;
}

mano_audio_format_t mano_audio_format_probe_detect(const char *path,
                                                   size_t path_size) {
    const mano_bytes_result_t prefix = mano_file_io_read_prefix(
        path, path_size, MANO_AUDIO_FORMAT_SNIFF_BYTES);

    if (prefix.status != MANO_OK || prefix.data == NULL) {
        free(prefix.data);
        return extension_format(path, path_size);
    }

    const uint8_t *head = prefix.data;
    const size_t size = prefix.size;
    mano_audio_format_t format = MANO_AUDIO_FORMAT_UNKNOWN;

    if (starts_with(head, size, 0U, "RIFF", 4U) &&
        starts_with(head, size, 8U, "WAVE", 4U)) {
        format = MANO_AUDIO_FORMAT_WAV;
    } else if (starts_with(head, size, 0U, "OggS", 4U)) {
        format = MANO_AUDIO_FORMAT_OGG;
    } else if (starts_with(head, size, 0U, "ID3", 3U) ||
               (size >= 2U && head[0] == 0xFFU && (head[1] & 0xE0U) == 0xE0U)) {
        format = MANO_AUDIO_FORMAT_MP3;
    } else {
        format = extension_format(path, path_size);
    }

    free(prefix.data);
    return format;
}
