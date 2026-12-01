#include "mano/game/core/headless.h"

#include <exception>
#include <string>

#include "mano/engine/core/log.h"
#include "mano/engine/i18n/locale.h"
#include "mano/engine/platform/file.h"

#include "mano/game/core/state.h"
#include "mano/game/data/package.h"

namespace mano::game::core {

bool headless_import(const std::string &package_path) {
    const state_handle game = open_headless_state();

    try {
        load_user_data(*game);
    } catch (const std::exception &error) {
        engine::core::log_error(engine::i18n::key::logUnexpectedError,
                                error.what());

        return false;
    }

    if (!engine::platform::file::exists(package_path)) {
        engine::core::log_error(engine::i18n::key::cliFileMissing,
                                package_path.c_str());

        return false;
    }

    try {
        const data::package_probe_result probe =
            data::probe_package(package_path);

        if (!probe.ok) {
            engine::core::log_error(engine::i18n::key::logImportFailed,
                                    probe.error.c_str());

            return false;
        }

        const bool is_map = probe.info.kind == data::package_kind::Map;
        std::string imported_id;

        const data::package_result result =
            is_map ? data::import_map(*game->data, package_path, false,
                                      imported_id)
                   : data::import_character(*game->data, package_path, false,
                                            imported_id);

        if (!result.ok) {
            engine::core::log_error(engine::i18n::key::logImportFailed,
                                    result.error.c_str());

            return false;
        }

        engine::core::log_info(
            is_map ? engine::i18n::key::logPackageImportedMap
                   : engine::i18n::key::logPackageImportedCharacter,
            probe.info.name.c_str());

        return true;
    } catch (const std::exception &error) {
        engine::core::log_error(engine::i18n::key::logUnexpectedError,
                                error.what());

        return false;
    }
}

} // namespace mano::game::core
