#include "manotete/engine/platform/memory.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "manotete/engine/core/status.h"

#if defined(__linux__) || defined(__ANDROID__)
static const char STATUS_PATH[] = "/proc/self/status";

static const size_t STATUS_LINE_CAPACITY = 256U;
#endif

// One `/proc/self/status` field, in kibibytes, converted to bytes.
static mano_status_t status_bytes(const char *field, size_t *out) {
#if defined(__linux__) || defined(__ANDROID__)
    FILE *status = fopen(STATUS_PATH, "r");

    if (status == NULL) {
        return MANO_ERR_IO;
    }

    const size_t field_length = strlen(field);
    char line[STATUS_LINE_CAPACITY];
    bool found = false;
    size_t bytes = 0U;

    while (!found && fgets(line, (int)sizeof(line), status) != NULL) {
        if (strncmp(line, field, field_length) != 0) {
            continue;
        }

        const char *digits = line;

        while (*digits != '\0' && (*digits < '0' || *digits > '9')) {
            ++digits;
        }

        if (*digits == '\0') {
            break;
        }

        size_t kibibytes = 0U;

        while (*digits >= '0' && *digits <= '9') {
            kibibytes = kibibytes * 10U + (size_t)(*digits - '0');
            ++digits;
        }

        bytes = kibibytes * 1024U;
        found = true;
    }

    (void)fclose(status);

    if (!found) {
        return MANO_ERR_IO;
    }

    *out = bytes;
    return MANO_OK;
#else
    (void)field;
    (void)out;
    return MANO_ERR_UNSUPPORTED;
#endif
}

mano_status_t mano_memory_resident_bytes(size_t *out) {
    if (out == NULL) {
        return MANO_ERR_INVALID;
    }

    return status_bytes("VmRSS:", out);
}

mano_status_t mano_memory_peak_resident_bytes(size_t *out) {
    if (out == NULL) {
        return MANO_ERR_INVALID;
    }

    return status_bytes("VmHWM:", out);
}
