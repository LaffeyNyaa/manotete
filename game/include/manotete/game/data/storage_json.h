#pragma once

#include <optional>
#include <string>

#include <nlohmann/json.hpp>

namespace manotete::game::data::storage_detail {

/** Parses `file_name` inside `directory`; empty when the file is missing or
    unreadable, so one damaged entity never stops the whole load. */
std::optional<nlohmann::ordered_json>
read_document(const std::string &directory, const char *file_name);

} // namespace manotete::game::data::storage_detail
