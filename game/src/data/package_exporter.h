#ifndef MANOTETE_GAME_DATA_PACKAGE_EXPORTER_H
#define MANOTETE_GAME_DATA_PACKAGE_EXPORTER_H

#include <string>
#include <string_view>
#include <vector>

#include "manotete/game/data/package.h"

namespace manotete::game::data {
class store;
} // namespace manotete::game::data

namespace manotete::game::data::detail {
/// Writes one entity package: its manifest plus every asset file the manifest
/// lists, staged through a temporary file so a failed write leaves the previous
/// package standing.
class package_exporter {
  public:
    /// Packages `entity_file`, named by `root`, together with `extra_assets` as
    /// the entity `id`/`name`; an extra asset outside `root` refuses the write.
    /// @param data Store holding the in-memory library and its documents.
    /// @param root Entity folder prefix every packaged asset must sit under.
    /// @param entity_file Document file of the entity, relative to `root`.
    /// @param kind_text Manifest `kind` of the package.
    /// @param id Manifest `id`, the folder the package was exported from.
    /// @param name Manifest `name`, the display name the entity lands under.
    /// @param extra_assets Further files to package, relative to the user
    /// directory; an empty entry names no file and is skipped.
    /// @param output_path Destination archive or content URI.
    /// @return The localized outcome; `ok` when the package landed.
    /// @throws std::bad_alloc when a buffer, string or container grows.
    static package_result
    write_entity(const store &data, const std::string &root,
                 const std::string &entity_file, std::string_view kind_text,
                 const std::string &id, const std::string &name,
                 const std::vector<std::string> &extra_assets,
                 const std::string &output_path);

  private:
    struct impl;
};
} // namespace manotete::game::data::detail

#endif // MANOTETE_GAME_DATA_PACKAGE_EXPORTER_H
