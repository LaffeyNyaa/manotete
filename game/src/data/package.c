#include "manotete/game/data/package.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/json.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/platform/archive.h"
#include "manotete/game/data/package_shared.h"

void mano_package_info_destroy(mano_package_info_t *info) {
    if (info == NULL) {
        return;
    }

    free(info->source_id);
    free(info->id);
    free(info->name);
    *info = (mano_package_info_t){0};
}

void mano_package_result_destroy(mano_package_result_t *result) {
    if (result == NULL) {
        return;
    }

    free(result->error);
    *result = (mano_package_result_t){false, NULL};
}

void mano_package_probe_result_destroy(mano_package_probe_result_t *result) {
    if (result == NULL) {
        return;
    }

    mano_package_info_destroy(&result->info);
    free(result->error);
    *result = (mano_package_probe_result_t){false, {0}, NULL};
}

mano_package_probe_result_t
mano_package_probe_package(const char *package_path, size_t package_path_size) {
    mano_archive_entry_list_t *entries = NULL;
    mano_json_t *manifest = NULL;
    mano_package_info_t info = {0};

    char *error = mano_package_io_load_package(package_path, package_path_size,
                                               &entries, &manifest, &info);

    mano_json_destroy(manifest);
    mano_archive_entry_list_destroy(entries);

    if (error != NULL) {
        mano_package_info_destroy(&info);
        return (mano_package_probe_result_t){false, {0}, error};
    }

    return (mano_package_probe_result_t){true, info, NULL};
}
