#include "manotete/tools/format/targets.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
// MSVC deprecates the POSIX name of strdup.
#define mano_strdup _strdup
#else
#include <dirent.h>
#include <sys/stat.h>
#define mano_strdup strdup
#endif

#include "manotete/tools/format/targets_types.h"
#include "manotete/tools/format/text.h"

static const char *const MANO_SKIP_DIRS[] = {
    "build",           "third_party",  "licenses",   "generated",
    "vcpkg_installed", "out",          ".git",       ".trae",
    ".gradle",         ".cache",       ".vs",        ".idea",
    ".vscode",         "node_modules", "CMakeFiles", ".build"};

static const char *const MANO_SKIP_FILES[] = {"shaders_embedded.h"};

static const char *const MANO_SKIP_SUFFIXES[] = {".patch", ".diff"};

// Source paths may reuse a generated-output directory name; such paths stay
// format-able.
static const char *const MANO_EXEMPT_PREFIX[] = {"scripts", "build"};

static const size_t MANO_MAX_TEXT_BYTES = 4U * 1024U * 1024U;

static const char *const MANO_CLANG_SUFFIXES[] = {".h", ".c"};

static const char *const MANO_SHADER_SUFFIXES[] = {".vert", ".frag", ".comp"};

static const char *const MANO_PRETTIER_SUFFIXES[] = {".json", ".md", ".yaml",
                                                     ".yml"};

static bool name_in(const char *name, const char *const *names, size_t count) {
    for (size_t index = 0; index < count; index++) {
        if (strcmp(name, names[index]) == 0) {
            return true;
        }
    }

    return false;
}

static void split_suffix(const char *name, char *suffix, size_t capacity) {
    const char *dot = strrchr(name, '.');

    if (!dot || dot == name) {
        suffix[0] = '\0';
        return;
    }

    size_t index = 0;

    for (; dot[index] != '\0' && index + 1U < capacity; index++) {
        suffix[index] = (char)tolower((unsigned char)dot[index]);
    }

    suffix[index] = '\0';
}

static bool suffix_in(const char *suffix, const char *const *suffixes,
                      size_t count) {
    for (size_t index = 0; index < count; index++) {
        if (strcmp(suffix, suffixes[index]) == 0) {
            return true;
        }
    }

    return false;
}

static mano_format_group_t target_group(const char *name) {
    char suffix[64];
    split_suffix(name, suffix, sizeof(suffix));

    if (suffix_in(suffix, MANO_CLANG_SUFFIXES, 2U)) {
        return MANO_GROUP_CLANG;
    }

    if (suffix_in(suffix, MANO_SHADER_SUFFIXES, 3U)) {
        return MANO_GROUP_SHADER;
    }

    if (strcmp(name, "CMakeLists.txt") == 0 || strcmp(suffix, ".cmake") == 0) {
        return MANO_GROUP_CMAKE;
    }

    if (suffix_in(suffix, MANO_PRETTIER_SUFFIXES, 4U)) {
        if (strcmp(suffix, ".json") == 0) {
            return MANO_GROUP_PRETTIER_JSON;
        }

        if (strcmp(suffix, ".md") == 0) {
            return MANO_GROUP_PRETTIER_MARKDOWN;
        }

        return MANO_GROUP_PRETTIER_YAML;
    }

    return MANO_GROUP_NONE;
}

// A path component may use a skipped directory name only when the whole prefix
// matches an exemption.
static bool in_skipped_directory(const char *const *components, size_t count) {
    for (size_t index = 0; index < count; index++) {
        if (!name_in(components[index], MANO_SKIP_DIRS,
                     sizeof(MANO_SKIP_DIRS) / sizeof(char *))) {
            continue;
        }

        bool exempt = count >= index + 1U &&
                      index + 1U == sizeof(MANO_EXEMPT_PREFIX) / sizeof(char *);

        if (exempt) {
            exempt = true;

            for (size_t step = 0; step <= index; step++) {
                if (strcmp(components[step], MANO_EXEMPT_PREFIX[step]) != 0) {
                    exempt = false;
                    break;
                }
            }
        }

        if (!exempt) {
            return true;
        }
    }

    return false;
}

static mano_status_t push_text_file(mano_targets_t *targets, char *path,
                                    char *data, size_t size,
                                    mano_format_group_t group) {
    if (targets->text_count == targets->text_capacity) {
        size_t grown =
            targets->text_capacity ? targets->text_capacity * 2U : 256U;

        mano_text_file_t *moved =
            realloc(targets->text_files, grown * sizeof(mano_text_file_t));

        if (!moved) {
            return MANO_ERROR_OUT_OF_MEMORY;
        }

        targets->text_files = moved;
        targets->text_capacity = grown;
    }

    mano_text_file_t *file = &targets->text_files[targets->text_count++];
    file->path = path;
    file->data = data;
    file->size = size;
    file->group = group;
    return MANO_OK;
}

static mano_status_t record_file(mano_targets_t *targets, const char *directory,
                                 const char *const *components,
                                 size_t component_count, const char *name) {
    mano_format_group_t group = target_group(name);

    if (name_in(name, MANO_SKIP_FILES,
                sizeof(MANO_SKIP_FILES) / sizeof(char *))) {
        if (group != MANO_GROUP_NONE) {
            targets->skipped++;
        }

        return MANO_OK;
    }

    char suffix[64];
    split_suffix(name, suffix, sizeof(suffix));

    if (suffix_in(suffix, MANO_SKIP_SUFFIXES,
                  sizeof(MANO_SKIP_SUFFIXES) / sizeof(char *))) {
        return MANO_OK;
    }

    size_t joined_size = strlen(directory) + 1U + strlen(name) + 1U;
    char *path = malloc(joined_size);

    if (!path) {
        return MANO_ERROR_OUT_OF_MEMORY;
    }

#ifdef _WIN32
    snprintf(path, joined_size, "%s\\%s", directory, name);
#else
    snprintf(path, joined_size, "%s/%s", directory, name);
#endif

    mano_text_result_t read;

    mano_status_t status =
        mano_text_read_file(path, MANO_MAX_TEXT_BYTES, &read);

    if (status != MANO_OK) {
        // Unreadable or oversized files are simply not text targets.
        free(path);
        return status == MANO_ERROR_OUT_OF_MEMORY ? status : MANO_OK;
    }

    status = push_text_file(targets, path, read.text, strlen(read.text), group);

    if (status != MANO_OK) {
        free(path);
        free(read.text);
    }

    (void)components;
    (void)component_count;
    return status;
}

static mano_status_t push_component(char ***components, size_t *count,
                                    size_t *capacity, const char *name) {
    if (*count == *capacity) {
        size_t grown = *capacity ? *capacity * 2U : 8U;
        char **moved = realloc(*components, grown * sizeof(char *));

        if (!moved) {
            return MANO_ERROR_OUT_OF_MEMORY;
        }

        *components = moved;
        *capacity = grown;
    }

    (*components)[*count] = mano_strdup(name);

    if (!(*components)[*count]) {
        return MANO_ERROR_OUT_OF_MEMORY;
    }

    (*count)++;
    return MANO_OK;
}

static mano_status_t walk_directory(mano_targets_t *targets,
                                    const char *directory, char **components,
                                    size_t component_count,
                                    size_t component_capacity) {
#ifdef _WIN32
    size_t pattern_size = strlen(directory) + 4U;
    char *pattern = malloc(pattern_size);

    if (!pattern) {
        return MANO_ERROR_OUT_OF_MEMORY;
    }

    snprintf(pattern, pattern_size, "%s\\*", directory);

    WIN32_FIND_DATAA data;
    HANDLE handle = FindFirstFileA(pattern, &data);
    free(pattern);

    if (handle == INVALID_HANDLE_VALUE) {
        return MANO_ERROR_IO;
    }
#else
    DIR *stream = opendir(directory);

    if (!stream) {
        return MANO_ERROR_IO;
    }

#endif

    mano_status_t status = MANO_OK;

    for (;;) {
#ifdef _WIN32
        const char *name = data.cFileName;

        bool is_directory =
            (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
#else
        struct dirent *entry = readdir(stream);

        if (!entry) {
            break;
        }

        const char *name = entry->d_name;
        bool is_directory = entry->d_type == DT_DIR;

        if (is_directory || entry->d_type == DT_UNKNOWN) {
            struct stat info;
            size_t joined_size = strlen(directory) + 1U + strlen(name) + 1U;
            char *joined = malloc(joined_size);

            if (!joined) {
                status = MANO_ERROR_OUT_OF_MEMORY;
                break;
            }

            snprintf(joined, joined_size, "%s/%s", directory, name);
            is_directory = stat(joined, &info) == 0 && S_ISDIR(info.st_mode);
            free(joined);
        }
#endif

        if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) {
#ifdef _WIN32
            if (!FindNextFileA(handle, &data)) {
                break;
            }
#endif

            continue;
        }

        if (is_directory) {
            const char **child =
                malloc((component_count + 1U) * sizeof(char *));

            if (!child) {
                status = MANO_ERROR_OUT_OF_MEMORY;
                break;
            }

            for (size_t index = 0; index < component_count; index++) {
                child[index] = components[index];
            }

            child[component_count] = name;

            if (in_skipped_directory(child, component_count + 1U)) {
                free(child);

#ifdef _WIN32
                if (!FindNextFileA(handle, &data)) {
                    break;
                }
#endif

                continue;
            }

            status = push_component(&components, &component_count,
                                    &component_capacity, name);

            free(child);

            if (status == MANO_OK) {
#ifdef _WIN32
                size_t child_size = strlen(directory) + 1U + strlen(name) + 1U;
                char *child_directory = malloc(child_size);

                if (!child_directory) {
                    status = MANO_ERROR_OUT_OF_MEMORY;
                } else {
                    snprintf(child_directory, child_size, "%s\\%s", directory,
                             name);

                    status =
                        walk_directory(targets, child_directory, components,
                                       component_count, component_capacity);

                    free(child_directory);
                }
#else
                size_t child_size = strlen(directory) + 1U + strlen(name) + 1U;
                char *child_directory = malloc(child_size);

                if (!child_directory) {
                    status = MANO_ERROR_OUT_OF_MEMORY;
                } else {
                    snprintf(child_directory, child_size, "%s/%s", directory,
                             name);

                    status =
                        walk_directory(targets, child_directory, components,
                                       component_count, component_capacity);

                    free(child_directory);
                }
#endif

                component_count--;
                free(components[component_count]);
            }
        } else {
            status = record_file(targets, directory, (const char **)components,
                                 component_count, name);
        }

        if (status != MANO_OK) {
            break;
        }

#ifdef _WIN32
        if (!FindNextFileA(handle, &data)) {
            break;
        }
#endif
    }

#ifdef _WIN32
    FindClose(handle);
#else
    closedir(stream);
#endif

    return status;
}

static int compare_paths(const void *left, const void *right) {
    const mano_text_file_t *first = left;
    const mano_text_file_t *second = right;
    return strcmp(first->path, second->path);
}

static mano_status_t push_group_index(mano_group_list_t *list, size_t index) {
    if (list->count == list->capacity) {
        size_t grown = list->capacity ? list->capacity * 2U : 64U;
        size_t *moved = realloc(list->items, grown * sizeof(size_t));

        if (!moved) {
            return MANO_ERROR_OUT_OF_MEMORY;
        }

        list->items = moved;
        list->capacity = grown;
    }

    list->items[list->count++] = index;
    return MANO_OK;
}

mano_status_t mano_targets_collect(const char *root, mano_targets_t *targets) {
    memset(targets, 0, sizeof(*targets));

    char **components = NULL;
    size_t component_count = 0;
    size_t component_capacity = 0;

    mano_status_t status = walk_directory(targets, root, components,
                                          component_count, component_capacity);

    free(components);

    if (status != MANO_OK) {
        return status;
    }

    qsort(targets->text_files, targets->text_count, sizeof(mano_text_file_t),
          compare_paths);

    for (size_t index = 0; index < targets->text_count; index++) {
        mano_format_group_t group = targets->text_files[index].group;

        if (group == MANO_GROUP_NONE) {
            continue;
        }

        status = push_group_index(&targets->groups[group], index);

        if (status != MANO_OK) {
            return status;
        }
    }

    return MANO_OK;
}

void mano_targets_release(mano_targets_t *targets) {
    for (size_t index = 0; index < targets->text_count; index++) {
        free(targets->text_files[index].path);
        free(targets->text_files[index].data);
    }

    free(targets->text_files);

    for (size_t group = 0; group < MANO_GROUP_COUNT; group++) {
        free(targets->groups[group].items);
    }

    memset(targets, 0, sizeof(*targets));
}
