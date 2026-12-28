#ifndef MANOTETE_ENGINE_ONLINE_DASHSCOPE_JSON_READER_H
#define MANOTETE_ENGINE_ONLINE_DASHSCOPE_JSON_READER_H

#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include "manotete/engine/online/dashscope_types.h"

namespace manotete::engine::online {
/// Reads enrolled-voice entries out of DashScope customization responses.
class dashscope_json_reader {
  public:
    /// @return The voice entry with every recognized string field filled.
    static dashscope_voice_entry voice_entry_of(const nlohmann::json &item);

  private:
    static void assign_string_field(const nlohmann::json &object,
                                    std::string_view key, std::string &out);
};
} // namespace manotete::engine::online

#endif // MANOTETE_ENGINE_ONLINE_DASHSCOPE_JSON_READER_H
