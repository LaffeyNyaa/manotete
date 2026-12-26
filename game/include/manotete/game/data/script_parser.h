#ifndef MANOTETE_GAME_DATA_SCRIPT_PARSER_H
#define MANOTETE_GAME_DATA_SCRIPT_PARSER_H

#include <string>
#include <string_view>

namespace manotete::game::data {
class store;
} // namespace manotete::game::data

namespace manotete::game::data::detail {
/// Reads one stored script into the library: its script.json, then the snapshot
/// sidecars, repairing the voice paths an older folder name left behind.
class script_parser {
  public:
    /// Loads `<directory>/script.json` as the script named `name` and appends
    /// it to `data`; false when the document is missing or unreadable.
    /// @param data Store holding the in-memory library and its documents.
    /// @param directory Folder the script document sits in.
    /// @param name Folder name of the script.
    /// @return True when the script joined the library.
    /// @throws std::bad_alloc when a document, string or container grows.
    static bool parse_script(store &data, const std::string &directory,
                             std::string_view name);

  private:
    struct impl;
};
} // namespace manotete::game::data::detail

#endif // MANOTETE_GAME_DATA_SCRIPT_PARSER_H
