#include "manotete/game/recording/temp_directory.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/game/recording/recording_text.h"

struct mano_temp_directory {
    char *dir_path;
};

mano_temp_directory_t *mano_temp_directory_create(const char *path,
                                                  size_t path_size) {
    mano_temp_directory_t *directory = malloc(sizeof(*directory));

    if (directory == NULL) {
        return NULL;
    }

    directory->dir_path = NULL;

    if (path != NULL && path_size != 0U) {
        mano_text_result_t owned = mano_recording_text_copy(path, path_size);

        if (owned.status != MANO_OK) {
            free(directory);
            return NULL;
        }

        directory->dir_path = owned.text;
    }

    return directory;
}

void mano_temp_directory_destroy(mano_temp_directory_t *directory) {
    if (directory == NULL) {
        return;
    }

    if (directory->dir_path != NULL) {
        mano_file_io_remove_tree_quiet(directory->dir_path,
                                       strlen(directory->dir_path));

        free(directory->dir_path);
    }

    free(directory);
}

void mano_temp_directory_release(mano_temp_directory_t *directory) {
    if (directory != NULL) {
        free(directory->dir_path);
        directory->dir_path = NULL;
    }
}

const char *mano_temp_directory_path(const mano_temp_directory_t *directory) {
    return directory == NULL || directory->dir_path == NULL
               ? ""
               : directory->dir_path;
}
