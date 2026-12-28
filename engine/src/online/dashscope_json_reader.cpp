#include "manotete/engine/online/dashscope_json_reader.h"

#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

namespace manotete::engine::online {
void dashscope_json_reader::assign_string_field(const nlohmann::json &object,
                                                std::string_view key,
                                                std::string &out) {
    // nlohmann's key lookups take std::string, not a view.
    const std::string name{key};

    if (object.contains(name) && object.at(name).is_string()) {
        out = object.at(name).get<std::string>();
    }
}

dashscope_voice_entry
dashscope_json_reader::voice_entry_of(const nlohmann::json &item) {
    dashscope_voice_entry entry;

    assign_string_field(item, "voice_id", entry.voice_id);

    assign_string_field(item, "target_model", entry.target_model);

    assign_string_field(item, "status", entry.status);

    return entry;
}
} // namespace manotete::engine::online
