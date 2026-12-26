#ifndef MANOTETE_GAME_EDITOR_IMPORT_INTERNAL_TYPES_H
#define MANOTETE_GAME_EDITOR_IMPORT_INTERNAL_TYPES_H

#include <string>
#include <string_view>

#include "manotete/game/editor/editor.h"

namespace manotete::game::editor {
namespace detail {
class import_flow;
} // namespace detail

/// What a finished job applies to: the data the conversion belongs to, plus the
/// flags that decide which parts of it the commit has to save.
struct import_owner {
    data::character *character_data = nullptr;
    data::map *map_data = nullptr;
    data::script_document *script_data = nullptr;
    std::string *relative = nullptr;
    std::string_view category;
    std::string_view id;
    bool save_character = false;
    bool save_map = false;
    bool save_script = false;
    bool forget = false;
    bool music = false;
    bool preset_voice = false;
};

/// Where a picked file lands: the directory, the fixed name or generated stem
/// the kind calls for, and the prefix a random name starts with. `name` may
/// view `generated_name`; the spec lives only through target resolution, so
/// the view never outlives the string it points into.
struct import_target_spec {
    std::string directory;
    std::string generated_name;
    std::string_view name;
    std::string_view prefix;
};

/// One file-dialog import kind: how a picked file resolves to a destination,
/// and which data its finished job belongs to.
struct import_kind_entry {
    core::dialog_kind kind;

    bool (detail::import_flow::*resolve_target)(import_job &, std::string_view,
                                                import_target_spec &) const;

    bool (detail::import_flow::*resolve_owner)(import_job &,
                                               import_owner &) const;
};
} // namespace manotete::game::editor

#endif // MANOTETE_GAME_EDITOR_IMPORT_INTERNAL_TYPES_H
