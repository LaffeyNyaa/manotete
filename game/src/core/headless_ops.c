#include "manotete/game/core/headless_ops.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/package.h"

bool mano_headless_import(const char *package_path, size_t package_path_size) {
    mano_game_t *game = mano_game_create();
    bool exists = false;
    bool is_map;
    bool ok = false;
    char *imported_id = NULL;
    mano_package_probe_result_t probe;
    mano_package_result_t result;

    if (game == NULL) {
        mano_log_message(MANO_LOG_LEVEL_ERROR, "logUnexpectedError");
        return false;
    }

    mano_game_load_user_data(game);

    if (mano_file_io_exists(package_path, package_path_size, &exists) !=
            MANO_OK ||
        !exists) {
        mano_log_message_args(MANO_LOG_LEVEL_ERROR, "cliFileMissing",
                              package_path == NULL ? "" : package_path);

        mano_game_destroy(game);
        return false;
    }

    probe = mano_package_probe_package(package_path, package_path_size);

    if (!probe.ok) {
        mano_log_message_args(MANO_LOG_LEVEL_ERROR, "logImportFailed",
                              probe.error == NULL ? "" : probe.error);

        mano_package_probe_result_destroy(&probe);
        mano_game_destroy(game);
        return false;
    }

    is_map = probe.info.kind == MANO_PACKAGE_KIND_MAP;

    result =
        is_map ? mano_package_import_map(mano_game_data(game), package_path,
                                         package_path_size, false, &imported_id)
               : mano_package_import_character(mano_game_data(game),
                                               package_path, package_path_size,
                                               false, &imported_id);

    if (!result.ok) {
        mano_log_message_args(MANO_LOG_LEVEL_ERROR, "logImportFailed",
                              result.error == NULL ? "" : result.error);
    } else {
        mano_log_message_args(MANO_LOG_LEVEL_INFO,
                              is_map ? "logPackageImportedMap"
                                     : "logPackageImportedCharacter",
                              probe.info.name == NULL ? "" : probe.info.name);

        ok = true;
    }

    free(imported_id);
    mano_package_result_destroy(&result);
    mano_package_probe_result_destroy(&probe);
    mano_game_destroy(game);
    return ok;
}
