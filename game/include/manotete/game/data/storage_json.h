#ifndef MANOTETE_GAME_DATA_STORAGE_JSON_H
#define MANOTETE_GAME_DATA_STORAGE_JSON_H

#include <optional>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

namespace manotete::game::data::storage_detail {
/** Parses `file_name` inside `directory`; empty when the file is missing or
    unreadable, so one damaged entity never stops the whole load. */
std::optional<nlohmann::ordered_json>
read_document(const std::string &directory, std::string_view file_name);
} // namespace manotete::game::data::storage_detail

#endif // MANOTETE_GAME_DATA_STORAGE_JSON_H
