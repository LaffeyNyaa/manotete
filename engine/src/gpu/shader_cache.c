#include "manotete/engine/gpu/shader_cache.h"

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

#define SHADER_CACHE_SUBDIR "cache/shaders"

static mano_text_result_t empty_text(void) {
    const mano_text_result_t result = {MANO_OK, NULL};
    return result;
}

mano_text_result_t mano_shader_cache_directory(void) {
    mano_text_result_t user = mano_paths_pref_directory();

    if (user.status != MANO_OK) {
        return user;
    }

    if (user.text == NULL || user.text[0] == '\0') {
        free(user.text);
        return empty_text();
    }

    const size_t user_size = strlen(user.text);

    mano_text_result_t directory =
        mano_file_join(user.text, user_size, SHADER_CACHE_SUBDIR,
                       sizeof(SHADER_CACHE_SUBDIR) - 1U);

    free(user.text);

    if (directory.status != MANO_OK) {
        return directory;
    }

    (void)mano_file_io_make_dir(directory.text, strlen(directory.text));
    return directory;
}

void mano_shader_cache_clear(void) {
    mano_text_result_t directory = mano_shader_cache_directory();

    if (directory.status != MANO_OK || directory.text == NULL ||
        directory.text[0] == '\0') {
        free(directory.text);
        return;
    }

    const size_t size = strlen(directory.text);

    (void)mano_file_io_remove_tree(directory.text, size);
    (void)mano_file_io_make_dir(directory.text, size);

    mano_log_message(MANO_LOG_LEVEL_INFO,
                     mano_i18n_embedded_key_logShaderCacheCleared);

    free(directory.text);
}
