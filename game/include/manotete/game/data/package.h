#ifndef MANOTETE_GAME_DATA_PACKAGE_H
#define MANOTETE_GAME_DATA_PACKAGE_H

#include <cstdint>
#include <string>
#include <string_view>

#include "manotete/game/data/model.h"

namespace manotete::game::data {
enum class package_kind : std::uint8_t { Map, Character };

/// Result of a package operation; the error is already localized.
struct package_result {
    bool ok = false;
    std::string error;
};

struct package_info {
    package_kind kind = package_kind::Map;

    /// The folder the package was exported from; packages made before ids
    /// became display names carry a generated id here.
    std::string source_id;

    /// The trimmed display name, which is also the id and folder the entity
    /// lands in.
    std::string id;

    std::string name;
};

/// Result of reading a package manifest without writing anything.
struct package_probe_result {
    bool ok = false;
    package_info info;
    std::string error;
};

/// Map and character package file operations; errors are already localized.
class package_ops {
  public:
    /// Reads only the manifest of a package.
    static package_probe_result probe_package(const std::string &package_path);

    static package_result export_map(const store &data, const map &target,
                                     const std::string &output_path);

    static package_result export_character(const store &data,
                                           const character &target,
                                           const std::string &output_path);

    /// Imports a map package, replacing an existing map only when allowed.
    static package_result import_map(const store &data,
                                     const std::string &package_path,
                                     bool overwrite, std::string &imported_id);

    /// Imports a character package, replacing an existing character only when
    /// allowed.
    static package_result import_character(const store &data,
                                           const std::string &package_path,
                                           bool overwrite,
                                           std::string &imported_id);
};

/// The suffix an exported package carries, so a file the user typed by hand
/// keeps the name the importer looks for.
inline constexpr std::string_view map_package_extension = ".manotetemap";

inline constexpr std::string_view character_package_extension =
    ".manotetecharacter";
} // namespace manotete::game::data

#endif // MANOTETE_GAME_DATA_PACKAGE_H
