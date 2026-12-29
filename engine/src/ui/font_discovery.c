#include "manotete/engine/ui/font_discovery.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <freetype/freetype.h>
#include <ft2build.h>

#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/platform/env.h"
#include "manotete/engine/platform/file_io.h"

static const char *const MANO_BODY_FILES[11] = {
    "msyh.ttc",
    "msyhbd.ttc",
    "simhei.ttf",
    "simsun.ttc",
    "Deng.ttf",
    "NotoSansCJK-Regular.ttc",
    "NotoSansSC-Regular.otf",
    "wqy-microhei.ttc",
    "wqy-zenhei.ttc",
    "DroidSansFallbackFull.ttf",
    "DroidSansFallback.ttf",
};

static const char *const MANO_TITLE_FILES[11] = {
    "msyhbd.ttc",
    "simhei.ttf",
    "msyh.ttc",
    "Deng.ttf",
    "simsun.ttc",
    "NotoSansCJK-Bold.ttc",
    "NotoSansCJK-Regular.ttc",
    "wqy-microhei.ttc",
    "wqy-zenhei.ttc",
    "DroidSansFallbackFull.ttf",
    "DroidSansFallback.ttf",
};

static const int MANO_SCAN_MAX_DEPTH = 8;
static const int MANO_SCAN_BEST_SCORE = 7;

typedef struct directory_list {
    char **items;
    size_t count;
    size_t capacity;
} directory_list;

static char *copy_range(const char *text, size_t size) {
    char *copy = (char *)malloc(size + 1U);

    if (copy == NULL) {
        return NULL;
    }

    if (size > 0U) {
        memcpy(copy, text, size);
    }

    copy[size] = '\0';

    return copy;
}

static char *join_path(const char *directory, size_t directory_size,
                       const char *name, size_t name_size, const char *suffix,
                       size_t suffix_size) {
    const size_t total = directory_size + 1U + name_size + suffix_size;
    char *joined = (char *)malloc(total + 1U);

    if (joined == NULL) {
        return NULL;
    }

    memcpy(joined, directory, directory_size);
    joined[directory_size] = '/';
    memcpy(joined + directory_size + 1U, name, name_size);

    if (suffix_size > 0U) {
        memcpy(joined + directory_size + 1U + name_size, suffix, suffix_size);
    }

    joined[total] = '\0';

    return joined;
}

static bool list_push(directory_list *list, char *item) {
    if (list->count == list->capacity) {
        const size_t grown = list->capacity == 0U ? 4U : list->capacity * 2U;
        char **items = (char **)realloc(list->items, grown * sizeof(char *));

        if (items == NULL) {
            return false;
        }

        list->items = items;
        list->capacity = grown;
    }

    list->items[list->count] = item;
    ++list->count;
    return true;
}

static void list_release(directory_list *list) {
    for (size_t index = 0; index < list->count; ++index) {
        free(list->items[index]);
    }

    free(list->items);
    list->items = NULL;
    list->count = 0U;
    list->capacity = 0U;
}

static mano_status_t collect_directories(directory_list *list) {
#if defined(__ANDROID__)
    static const char *const folders[3] = {
        "/system/fonts",
        "/product/fonts",
        "/vendor/fonts",
    };

    for (size_t index = 0; index < 3U; ++index) {
        char *item = copy_range(folders[index], strlen(folders[index]));

        if (item == NULL || !list_push(list, item)) {
            free(item);
            return MANO_ERR_ALLOC;
        }
    }
#elif defined(_WIN32)
    bool found = false;
    mano_text_result_t windir = mano_env_read("WINDIR", 6U, &found);
    char *item = NULL;

    if (windir.status == MANO_OK && found && windir.text != NULL &&
        windir.text[0] != '\0') {
        item =
            join_path(windir.text, strlen(windir.text), "", 0U, "/Fonts", 6U);
    } else {
        item = copy_range("C:/Windows/Fonts", 16U);
    }

    free(windir.text);

    if (item == NULL || !list_push(list, item)) {
        free(item);
        return MANO_ERR_ALLOC;
    }
#else
    static const char *const system_folders[2] = {
        "/usr/share/fonts",
        "/usr/local/share/fonts",
    };

    for (size_t index = 0; index < 2U; ++index) {
        char *item =
            copy_range(system_folders[index], strlen(system_folders[index]));

        if (item == NULL || !list_push(list, item)) {
            free(item);
            return MANO_ERR_ALLOC;
        }
    }

    bool found = false;
    mano_text_result_t home = mano_env_read("HOME", 4U, &found);

    if (home.status == MANO_OK && found && home.text != NULL &&
        home.text[0] != '\0') {
        char *item = join_path(home.text, strlen(home.text), "", 0U,
                               "/.local/share/fonts", 19U);

        if (item == NULL || !list_push(list, item)) {
            free(item);
            free(home.text);
            return MANO_ERR_ALLOC;
        }
    }

    free(home.text);
#endif

    return MANO_OK;
}

static mano_text_result_t pick_known_file(const char *const *files,
                                          size_t file_count) {
    mano_text_result_t out = {MANO_OK, NULL};
    directory_list directories = {NULL, 0U, 0U};

    mano_status_t status = collect_directories(&directories);

    for (size_t directory_index = 0;
         status == MANO_OK && directory_index < directories.count;
         ++directory_index) {
        const char *directory = directories.items[directory_index];
        const size_t directory_size = strlen(directory);

        for (size_t file_index = 0; file_index < file_count; ++file_index) {
            const char *file = files[file_index];

            char *candidate = join_path(directory, directory_size, file,
                                        strlen(file), "", 0U);

            bool exists = false;

            if (candidate == NULL) {
                status = MANO_ERR_ALLOC;
                break;
            }

            if (mano_file_io_exists(candidate, strlen(candidate), &exists) ==
                    MANO_OK &&
                exists) {
                out.text = candidate;
                list_release(&directories);
                return out;
            }

            free(candidate);
        }
    }

    list_release(&directories);
    out.status = status;
    return out;
}

static bool has_font_extension(const char *name, size_t size) {
    if (size < 4U) {
        return false;
    }

    const char *extension = name + size - 4U;
    char folded[4];

    for (size_t index = 0; index < 4U; ++index) {
        const char value = extension[index];

        folded[index] =
            value >= 'A' && value <= 'Z' ? (char)(value + ('a' - 'A')) : value;
    }

    return memcmp(folded, ".ttf", 4U) == 0 || memcmp(folded, ".ttc", 4U) == 0 ||
           memcmp(folded, ".otf", 4U) == 0;
}

static int face_score(FT_Face face) {
    int score = 0;

    if (FT_Get_Char_Index(face, 0x5C11U) != 0) {
        score += 4;
    }

    if (FT_Get_Char_Index(face, 0x4E00U) != 0) {
        score += 2;
    }

    if (FT_Get_Char_Index(face, 0x0041U) != 0) {
        score += 1;
    }

    return score;
}

typedef struct fallback_search {
    FT_Library library;
    char *directory;
    size_t directory_size;
    char *best;
    int best_score;
    int depth;
    bool failed;
} fallback_search;

static bool visit_fallback(const char *name, size_t name_size,
                           bool is_directory, void *user) {
    fallback_search *search = (fallback_search *)user;

    if (name_size == 0U || name[0] == '.') {
        return !search->failed;
    }

    char *candidate = join_path(search->directory, search->directory_size, name,
                                name_size, "", 0U);

    if (candidate == NULL) {
        search->failed = true;
        return false;
    }

    if (is_directory) {
        if (search->depth < MANO_SCAN_MAX_DEPTH) {
            char *outer_directory = search->directory;
            const size_t outer_size = search->directory_size;

            search->directory = candidate;
            search->directory_size = strlen(candidate);
            ++search->depth;

            const mano_status_t status = mano_file_io_entries(
                search->directory, search->directory_size, "", 0U,
                MANO_FILE_ENTRY_FILTER_ALL, visit_fallback, search);

            --search->depth;
            search->directory = outer_directory;
            search->directory_size = outer_size;

            if (status != MANO_OK) {
                search->failed = true;
            }
        }

        free(candidate);
        return !search->failed && search->best_score < MANO_SCAN_BEST_SCORE;
    }

    if (!has_font_extension(name, name_size)) {
        free(candidate);
        return !search->failed;
    }

    FT_Face face = NULL;

    if (FT_New_Face(search->library, candidate, 0, &face) != 0) {
        free(candidate);
        return !search->failed;
    }

    const int score = face_score(face);
    FT_Done_Face(face);

    if (score > search->best_score) {
        free(search->best);
        search->best = candidate;
        search->best_score = score;
    } else {
        free(candidate);
    }

    return !search->failed && search->best_score < MANO_SCAN_BEST_SCORE;
}

static mano_text_result_t scan_fallback(void) {
    mano_text_result_t out = {MANO_OK, NULL};
    FT_Library library = NULL;

    if (FT_Init_FreeType(&library) != 0) {
        return out;
    }

    directory_list directories = {NULL, 0U, 0U};
    mano_status_t status = collect_directories(&directories);

    fallback_search search;
    search.library = library;
    search.directory = NULL;
    search.directory_size = 0U;
    search.best = NULL;
    search.best_score = 0;
    search.depth = 0;
    search.failed = false;

    for (size_t index = 0;
         status == MANO_OK && !search.failed && index < directories.count &&
         search.best_score < MANO_SCAN_BEST_SCORE;
         ++index) {
        search.directory = directories.items[index];
        search.directory_size = strlen(search.directory);

        const mano_status_t walk = mano_file_io_entries(
            search.directory, search.directory_size, "", 0U,
            MANO_FILE_ENTRY_FILTER_ALL, visit_fallback, &search);

        if (walk != MANO_OK) {
            status = walk;
        }
    }

    list_release(&directories);
    FT_Done_FreeType(library);

    if (status == MANO_OK && search.failed) {
        status = MANO_ERR_ALLOC;
    }

    if (status != MANO_OK || search.best_score <= 0) {
        free(search.best);
        out.status = status;
        return out;
    }

    out.text = search.best;
    return out;
}

mano_text_result_t mano_font_discovery_body(void) {
    mano_text_result_t known = pick_known_file(MANO_BODY_FILES, 11U);

    if (known.status != MANO_OK || known.text != NULL) {
        return known;
    }

    return scan_fallback();
}

mano_text_result_t mano_font_discovery_title(void) {
    mano_text_result_t known = pick_known_file(MANO_TITLE_FILES, 11U);

    if (known.status != MANO_OK || known.text != NULL) {
        return known;
    }

    return mano_font_discovery_body();
}

mano_text_result_t mano_font_discovery_fallback(void) {
    return scan_fallback();
}
