#ifndef MANOTETE_GAME_SCRIPT_PACKAGE_JSON_READER_H
#define MANOTETE_GAME_SCRIPT_PACKAGE_JSON_READER_H

#include <nlohmann/json.hpp>

#include "manotete/game/data/script.h"

namespace manotete::game::script::detail {
/// Builds a script document out of the scenes a package's manifest carries,
/// adding each scene and line through the document's own helpers so the import
/// keeps the same defaults a stored script gets.
struct package_json_reader {
    /// Appends one line of a package to the scene entry it belongs to, keeping
    /// only the fields the line schema defines.
    /// @param line_item Read-only JSON line borrowed for the call.
    /// @param result Caller-owned document the line is added to.
    /// @param scene_index Scene the line belongs to.
    /// @param entry Caller-owned scene entry the line is written into.
    /// @throws std::bad_alloc when the document's containers grow.
    static void read_line(const nlohmann::ordered_json &line_item,
                          data::script_document &result, int scene_index,
                          data::script_scene_entry &entry);

    /// Appends every scene the manifest lists, each named by its stored name or
    /// the localized default.
    /// @param scenes Read-only JSON scene array borrowed for the call.
    /// @param result Caller-owned document the scenes are added to.
    /// @throws std::bad_alloc when the document's containers grow.
    static void read_scenes(const nlohmann::ordered_json &scenes,
                            data::script_document &result);
};
} // namespace manotete::game::script::detail

#endif // MANOTETE_GAME_SCRIPT_PACKAGE_JSON_READER_H
