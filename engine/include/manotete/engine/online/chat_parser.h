#ifndef MANOTETE_ENGINE_ONLINE_CHAT_PARSER_H
#define MANOTETE_ENGINE_ONLINE_CHAT_PARSER_H

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include "manotete/engine/online/chat.h"

namespace manotete::engine::online {
/// Parses one non-streaming chat completion response into a `chat_result`.
class chat_parser {
  public:
    /// Parses one non-streaming completion response: `choices[0]`'s
    /// `finish_reason` and `message` (content, reasoning_content or reasoning,
    /// tool calls) plus the usage object.
    /// @throws std::runtime_error for a body that is not a JSON object, a
    /// top-level `error` object, missing or empty `choices`, and an answer
    /// carrying neither content nor tool calls, so a silent empty turn never
    /// goes unnoticed.
    /// @throws nlohmann::json::exception or std::bad_alloc on failure.
    static chat_result parse(std::string_view body);

    /// @return A short sanitized excerpt appended to chat error messages.
    /// @throws std::bad_alloc when a string grows.
    static std::string excerpt_suffix(std::string_view body);

  private:
    static void assign_count(std::uint32_t &target,
                             std::optional<std::uint32_t> value);

    static void apply_usage(const nlohmann::json &usage, chat_usage &out);
    static void read_message(const nlohmann::json &choice, chat_result &result);
};
} // namespace manotete::engine::online

#endif // MANOTETE_ENGINE_ONLINE_CHAT_PARSER_H
