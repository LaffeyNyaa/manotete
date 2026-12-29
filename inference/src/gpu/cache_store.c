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

bool mano_infer_cache_store_make_directory(const char *path) {
    if (path == NULL || path[0] == '\0') {
        return false;
    }

#ifdef _WIN32
    wchar_t *wide = cache_utf16(path);

    if (wide == NULL) {
        return false;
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
    return created;
#else
    char *copy = malloc(strlen(path) + 1U);

    if (copy == NULL) {
        return false;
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
    return created;
#endif
}

bool mano_infer_cache_store_read(const char *path, uint8_t **out_data,
                                 size_t *out_size) {
    if (out_data != NULL) {
        *out_data = NULL;
    }

    if (out_size != NULL) {
        *out_size = 0U;
    }

    if (path == NULL || out_data == NULL || out_size == NULL) {
        return false;
    }

#ifdef _WIN32
    wchar_t *wide = cache_utf16(path);

    if (wide == NULL) {
        return false;
    }

    HANDLE file = CreateFileW(wide, GENERIC_READ, FILE_SHARE_READ, NULL,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);

    free(wide);

    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }

    const DWORD size = GetFileSize(file, NULL);
    bool ok = size != INVALID_FILE_SIZE;
    uint8_t *data = NULL;

    if (ok && size != 0U) {
        data = malloc((size_t)size);
        ok = data != NULL;

        if (ok) {
            DWORD read = 0U;
            ok = ReadFile(file, data, size, &read, NULL) != 0 && read == size;
        }
    }

    (void)CloseHandle(file);

    if (!ok) {
        free(data);
        return false;
    }

    *out_data = data;
    *out_size = (size_t)size;
    return true;
#else
    FILE *file = fopen(path, "rb");

    if (file == NULL) {
        return false;
    }

    long size = -1L;

    if (fseek(file, 0L, SEEK_END) == 0) {
        size = ftell(file);
    }

    bool ok = size >= 0L;
    uint8_t *data = NULL;

    if (ok && size > 0L) {
        data = malloc((size_t)size);
        ok = data != NULL;

        if (ok) {
            ok = fseek(file, 0L, SEEK_SET) == 0 &&
                 fread(data, 1U, (size_t)size, file) == (size_t)size;
        }
    }

    (void)fclose(file);

    if (!ok) {
        free(data);
        return false;
    }

    *out_data = data;
    *out_size = (size_t)size;
    return true;
#endif
}

bool mano_infer_cache_store_write(const char *path, const void *data,
                                  size_t size) {
    if (path == NULL || (data == NULL && size != 0U)) {
        return false;
    }

    const size_t length = strlen(path);
    char *temporary = malloc(length + 5U);

    if (temporary == NULL) {
        return false;
    }

    memcpy(temporary, path, length);
    memcpy(temporary + length, ".tmp", 5U);

#ifdef _WIN32
    wchar_t *wide = cache_utf16(temporary);
    wchar_t *final_wide = cache_utf16(path);
    bool ok = false;

    if (wide != NULL && final_wide != NULL) {
        HANDLE file = CreateFileW(wide, GENERIC_WRITE, 0U, NULL, CREATE_ALWAYS,
                                  FILE_ATTRIBUTE_NORMAL, NULL);

        if (file != INVALID_HANDLE_VALUE) {
            ok = true;

            if (size != 0U) {
                DWORD written = 0U;

                ok = WriteFile(file, data, (DWORD)size, &written, NULL) != 0 &&
                     written == (DWORD)size;
            }

            ok = CloseHandle(file) != 0 && ok;
        }

        if (!ok) {
            (void)DeleteFileW(wide);
        } else if (MoveFileExW(wide, final_wide, MOVEFILE_REPLACE_EXISTING) ==
                   0) {
            (void)DeleteFileW(wide);
            ok = false;
        }
    }

    free(wide);
    free(final_wide);
    free(temporary);
    return ok;
#else
    FILE *file = fopen(temporary, "wb");
    bool ok = false;

    if (file != NULL) {
        const bool written = size == 0U || fwrite(data, 1U, size, file) == size;
        const bool closed = fclose(file) == 0;
        ok = written && closed && rename(temporary, path) == 0;

        if (!ok) {
            (void)remove(temporary);
        }
    }

    free(temporary);
    return ok;
#endif
}
