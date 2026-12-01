#pragma once

#include <string>

#include "mano/game/data/script.h"

namespace mano::game::script {

/** Extension of one exported script package. */
inline constexpr const char *script_package_extension = ".manoscript";

/** Result of a package operation; the error is already localized. */
struct package_result {
    bool ok = false;
    std::string error;
};

/** Writes one script and every asset it refers to into a single package. */
package_result export_script(const data::store &data,
                             const data::script_document &script,
                             const std::string &output_path);

/** Imports a package into the user directory and reports the new script id. */
package_result import_script(data::store &data, const std::string &package_path,
                             std::string &imported_id);

} // namespace mano::game::script
