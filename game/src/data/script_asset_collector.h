#ifndef MANOTETE_GAME_DATA_SCRIPT_ASSET_COLLECTOR_H
#define MANOTETE_GAME_DATA_SCRIPT_ASSET_COLLECTOR_H

#include <string>
#include <vector>

#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"

namespace manotete::game::data::detail {
/// Collects the library files one script document draws from: its scene images,
/// music, sprites and voices, each once and in first-reference order.
class script_asset_collector {
  public:
    /// @param script Script document being edited or exported.
    /// @param data Store holding the in-memory library and its documents.
    /// @return The distinct non-empty asset paths in first-reference order.
    /// @throws std::bad_alloc when a container or string grows.
    static std::vector<std::string> collect(const script_document &script,
                                            const store &data);

  private:
    struct impl;
};
} // namespace manotete::game::data::detail

#endif // MANOTETE_GAME_DATA_SCRIPT_ASSET_COLLECTOR_H
