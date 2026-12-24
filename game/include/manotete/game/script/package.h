#ifndef MANOTETE_GAME_SCRIPT_PACKAGE_H
#define MANOTETE_GAME_SCRIPT_PACKAGE_H

#include <string>
#include <string_view>

#include "manotete/game/data/script.h"

namespace manotete::game::script {
/// The suffix an exported script package carries.
inline constexpr std::string_view script_package_extension = ".manotetescript";

/// Result of a package operation; the error is already localized.
struct package_result {
    bool ok = false;
    std::string error;
};

class script_package_io {
  public:
    /// Writes one script and every asset it refers to into a single package.
    static package_result export_script(const data::store &data,
                                        const data::script_document &script,
                                        const std::string &output_path);

    /// Writes a package under the user directory and hands back the document to
    /// add to the store, so a worker can run it while the main thread draws.
    static package_result stage_script_import(const data::store &data,
                                              const std::string &package_path,
                                              data::script_document &document,
                                              std::string &imported_id);

    /// Imports a package into the user directory and reports the new script id.
    static package_result import_script(data::store &data,
                                        const std::string &package_path,
                                        std::string &imported_id);
};
} // namespace manotete::game::script

#endif // MANOTETE_GAME_SCRIPT_PACKAGE_H
