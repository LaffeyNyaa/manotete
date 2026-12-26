#ifndef MANOTETE_GAME_DATA_PACKAGE_IMPORTER_H
#define MANOTETE_GAME_DATA_PACKAGE_IMPORTER_H

#include <string>
#include <string_view>

#include "manotete/game/data/package.h"

namespace manotete::game::data {
class store;
} // namespace manotete::game::data

namespace manotete::game::data::detail {
/// Imports one entity package: it stages the assets beside the library,
/// rewrites the entity document to the display name it lands under, and swaps
/// the staged folder in only once every file is in place.
class package_importer {
  public:
    /// The library folder and document file one package kind lands in; bundled
    /// so a folder and a file can never trade places.
    struct slot {
        std::string_view category;
        std::string_view entity_file;
    };

    /// Imports `package_path` as `expected`, replacing a present entity only
    /// when `overwrite` allows it.
    /// @param data Store holding the in-memory library and its documents.
    /// @param package_path Read-only archive path or content URI.
    /// @param overwrite True when an existing entity may be replaced.
    /// @param imported_id Filled with the display name the entity landed under.
    /// @param expected Package kind the archive must carry.
    /// @param target Library folder and document file of that kind.
    /// @return The localized outcome; `ok` when the entity landed.
    /// @throws std::bad_alloc when a buffer, string or container grows.
    static package_result
    import_entity(const store &data, const std::string &package_path,
                  bool overwrite, std::string &imported_id,
                  package_kind expected, const slot &target);

  private:
    struct impl;
};
} // namespace manotete::game::data::detail

#endif // MANOTETE_GAME_DATA_PACKAGE_IMPORTER_H
