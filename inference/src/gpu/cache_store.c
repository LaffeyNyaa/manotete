#include "manotete/inference/gpu/cache_store.h"

#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <wchar.h>

#define NOMINMAX
#include <windows.h>
#else
#include <sys/stat.h>
#endif

#include "manotete/inference/gpu/cache.h"
#include "manotete/inference/gpu/env_reader.h"

#ifdef _WIN32
static wchar_t *cache_utf16(const char *text) {
    const int length = MultiByteToWideChar(CP_UTF8, 0U, text, -1, NULL, 0);

    if (length <= 0) {
        return NULL;
    }

    wchar_t *wide = calloc((size_t)length, sizeof(*wide));

    if (wide == NULL) {
        return NULL;
    }

    if (MultiByteToWideChar(CP_UTF8, 0U, text, -1, wide, length) <= 0) {
        free(wide);
        return NULL;
    }

    return wide;
}
#endif

char *mano_infer_cache_store_directory(void) {
    char *directory = NULL;
    const char *tail = "/Manotete/Manotete/cache/inference-shaders";
    mano_infer_env_reader_t *reader = mano_infer_env_reader_instance();

#ifdef _WIN32
    char *base =
        reader != NULL ? mano_infer_env_reader_read(reader, "APPDATA") : NULL;
#else
    char *base = reader != NULL
                     ? mano_infer_env_reader_read(reader, "XDG_DATA_HOME")
                     : NULL;

    // XDG_DATA_HOME is already the root of user data; without it the fallback
    // lives under HOME/.local/share.
    if (base == NULL || base[0] == '\0') {
        free(base);

        base =
            reader != NULL ? mano_infer_env_reader_read(reader, "HOME") : NULL;

        tail = "/.local/share/Manotete/Manotete/cache/inference-shaders";
    }
#endif

    if (base != NULL && base[0] != '\0') {
        directory = mano_infer_cache_join(base, tail);
    }

    free(base);
    return directory;
}

mano_status_t mano_infer_cache_store_make_directory(const char *path) {
    if (path == NULL || path[0] == '\0') {
        return MANO_ERR_INVALID;
    }

#ifdef _WIN32
    wchar_t *wide = cache_utf16(path);

    if (wide == NULL) {
        return MANO_ERR_ALLOC;
    }

    const size_t length = wcslen(wide);

    for (size_t index = 1U; index < length; ++index) {
        if (wide[index] != L'/' && wide[index] != L'\\') {
            continue;
        }

        if (index == 2U && wide[1U] == L':') {
            continue;
        }

        const wchar_t separator = wide[index];
        wide[index] = L'\0';
        (void)CreateDirectoryW(wide, NULL);
        wide[index] = separator;
    }

    const bool created = CreateDirectoryW(wide, NULL) != 0 ||
                         GetLastError() == ERROR_ALREADY_EXISTS;

    free(wide);
    return created ? MANO_OK : MANO_ERR_IO;
#else
    char *copy = malloc(strlen(path) + 1U);

    if (copy == NULL) {
        return MANO_ERR_ALLOC;
    }

    memcpy(copy, path, strlen(path) + 1U);

    for (size_t index = 1U; copy[index] != '\0'; ++index) {
        if (copy[index] != '/') {
            continue;
        }

        copy[index] = '\0';
        (void)mkdir(copy, 0700);
        copy[index] = '/';
    }

    const bool created = mkdir(copy, 0700) == 0 || errno == EEXIST;

    free(copy);
    return created ? MANO_OK : MANO_ERR_IO;
#endif
}

mano_status_t mano_infer_cache_store_read(const char *path, uint8_t **out_data,
                                          size_t *out_size) {
    if (out_data != NULL) {
        *out_data = NULL;
    }

    if (out_size != NULL) {
        *out_size = 0U;
    }

    if (path == NULL || out_data == NULL || out_size == NULL) {
        return MANO_ERR_INVALID;
    }

#ifdef _WIN32
    wchar_t *wide = cache_utf16(path);

    if (wide == NULL) {
        return MANO_ERR_ALLOC;
    }

    HANDLE file = CreateFileW(wide, GENERIC_READ, FILE_SHARE_READ, NULL,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);

    free(wide);

    if (file == INVALID_HANDLE_VALUE) {
        return GetLastError() == ERROR_FILE_NOT_FOUND ? MANO_ERR_NOT_FOUND
                                                      : MANO_ERR_IO;
    }

    const DWORD size = GetFileSize(file, NULL);
    mano_status_t status = size != INVALID_FILE_SIZE ? MANO_OK : MANO_ERR_IO;
    uint8_t *data = NULL;

    if (status == MANO_OK && size != 0U) {
        data = malloc((size_t)size);
        status = data != NULL ? MANO_OK : MANO_ERR_ALLOC;

        if (status == MANO_OK) {
            DWORD read = 0U;
            status =
                ReadFile(file, data, size, &read, NULL) != 0 && read == size
                    ? MANO_OK
                    : MANO_ERR_IO;
        }
    }

    (void)CloseHandle(file);

    if (status != MANO_OK) {
        free(data);
        return status;
    }

    *out_data = data;
    *out_size = (size_t)size;
    return MANO_OK;
#else
    FILE *file = fopen(path, "rb");

    if (file == NULL) {
        return errno == ENOENT ? MANO_ERR_NOT_FOUND : MANO_ERR_IO;
    }

    long size = -1L;

    if (fseek(file, 0L, SEEK_END) == 0) {
        size = ftell(file);
    }

    mano_status_t status = size >= 0L ? MANO_OK : MANO_ERR_IO;
    uint8_t *data = NULL;

    if (status == MANO_OK && size > 0L) {
        data = malloc((size_t)size);
        status = data != NULL ? MANO_OK : MANO_ERR_ALLOC;

        if (status == MANO_OK) {
            status = fseek(file, 0L, SEEK_SET) == 0 &&
                             fread(data, 1U, (size_t)size, file) == (size_t)size
                         ? MANO_OK
                         : MANO_ERR_IO;
        }
    }

    (void)fclose(file);

    if (status != MANO_OK) {
        free(data);
        return status;
    }

    *out_data = data;
    *out_size = (size_t)size;
    return MANO_OK;
#endif
}

mano_status_t mano_infer_cache_store_write(const char *path, const void *data,
                                           size_t size) {
    if (path == NULL || (data == NULL && size != 0U)) {
        return MANO_ERR_INVALID;
    }

    const size_t length = strlen(path);
    char *temporary = malloc(length + 5U);

    if (temporary == NULL) {
        return MANO_ERR_ALLOC;
    }

    memcpy(temporary, path, length);
    memcpy(temporary + length, ".tmp", 5U);

#ifdef _WIN32
    wchar_t *wide = cache_utf16(temporary);
    wchar_t *final_wide = cache_utf16(path);
    mano_status_t status = MANO_ERR_ALLOC;

    if (wide != NULL && final_wide != NULL) {
        status = MANO_ERR_IO;

        HANDLE file = CreateFileW(wide, GENERIC_WRITE, 0U, NULL, CREATE_ALWAYS,
                                  FILE_ATTRIBUTE_NORMAL, NULL);

        if (file != INVALID_HANDLE_VALUE) {
            status = MANO_OK;

            if (size != 0U) {
                DWORD written = 0U;

                status =
                    WriteFile(file, data, (DWORD)size, &written, NULL) != 0 &&
                            written == (DWORD)size
                        ? MANO_OK
                        : MANO_ERR_IO;
            }

            if (CloseHandle(file) == 0 && status == MANO_OK) {
                status = MANO_ERR_IO;
            }
        }

        if (status != MANO_OK) {
            (void)DeleteFileW(wide);
        } else if (MoveFileExW(wide, final_wide, MOVEFILE_REPLACE_EXISTING) ==
                   0) {
            (void)DeleteFileW(wide);
            status = MANO_ERR_IO;
        }
    }

    free(wide);
    free(final_wide);
    free(temporary);
    return status;
#else
    FILE *file = fopen(temporary, "wb");
    mano_status_t status = MANO_ERR_IO;

    if (file != NULL) {
        const bool written = size == 0U || fwrite(data, 1U, size, file) == size;
        const bool closed = fclose(file) == 0;
        status = written && closed && rename(temporary, path) == 0
                     ? MANO_OK
                     : MANO_ERR_IO;

        if (status != MANO_OK) {
            (void)remove(temporary);
        }
    }

    free(temporary);
    return status;
#endif
}
