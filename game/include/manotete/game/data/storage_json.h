#ifndef MANOTETE_GAME_DATA_STORAGE_JSON_H
#define MANOTETE_GAME_DATA_STORAGE_JSON_H

#include <optional>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include "manotete/game/data/model.h"

namespace manotete::game::data {
/// Reading and writing character.json and map.json documents.
class storage_detail {
  public:
    using json = nlohmann::ordered_json;

    /// Parses `file_name` inside `directory`; empty when the file is missing or
    /// unreadable, so one damaged entity never stops the whole load.
    static std::optional<json> read_document(const std::string &directory,
                                             std::string_view file_name);

    /// Parses a full character document the way character.json stores it,
    /// taking `id` as the folder id the paths self-heal towards; false when the
    /// root is not an object.
    static bool character_from_json(const json &root, std::string_view id,
                                    character &out);

    /// Parses a full map document the way map.json stores it; false when the
    /// root is not an object.
    static bool map_from_json(const json &root, std::string_view id, map &out);

    /// Writes a map as map.json stores it, the shape the library, the script
    /// snapshot and the package manifests all share.
    static json map_document_to_json(const map &map_data);

    static void parse_color(const json &root, character &out);
    static bool parse_expressions(const json &root, character &out);
    static void parse_terms(const json &root, character &out);
    static void parse_presets(const json &root, character &out);

    static bool parse_character_fields(const json &root, std::string_view id,
                                       character &out, bool &changed);

    static bool parse_character(const std::string &directory,
                                std::string_view id, character &out,
                                bool &changed);

    static void parse_musics(const json &root, map &out);

    static bool parse_map_fields(const json &root, std::string_view id,
                                 map &out, bool &changed);

    static bool parse_map(const std::string &directory, std::string_view id,
                          map &out, bool &changed);
};
} // namespace manotete::game::data

#endif // MANOTETE_GAME_DATA_STORAGE_JSON_H
