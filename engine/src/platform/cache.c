#include "manotete/engine/platform/cache.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/engine/platform/paths.h"

#include "locales_embedded.h"

static const char *const CACHE_DIRECTORIES[] = {
    "cache/shaders",
    "cache/fonts",
};

static bool clear_directory(const char *root, const char *subdirectory) {
    const mano_text_result_t directory =
        mano_file_join(root, strlen(root), subdirectory, strlen(subdirectory));

    if (directory.status != MANO_OK || directory.text == NULL) {
        free(directory.text);
        return false;
    }

    const size_t size = strlen(directory.text);

    (void)mano_file_io_remove_tree_quiet(directory.text, size);
    (void)mano_file_io_make_dir(directory.text, size);
    free(directory.text);
    return true;
}

void mano_cache_clear(void) {
    const mano_text_result_t user = mano_paths_pref_directory();

    if (user.status != MANO_OK || user.text == NULL || user.text[0] == '\0') {
        free(user.text);
        return;
    }

    bool cleared = false;

    for (size_t index = 0U;
         index < sizeof(CACHE_DIRECTORIES) / sizeof(CACHE_DIRECTORIES[0]);
         ++index) {
        cleared =
            clear_directory(user.text, CACHE_DIRECTORIES[index]) || cleared;
    }

    free(user.text);

    if (cleared) {
        mano_log_message(MANO_LOG_LEVEL_INFO,
                         mano_i18n_embedded_key_logCacheCleared);
    }
}
