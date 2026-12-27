#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include "manotete/game/net/bot_brain.h"
#include "manotete/game/net/tool_call_applier.h"

namespace manotete::game::net {
namespace {
using nlohmann::json;

/// One string member read out of a tool call's JSON arguments; bundled so a
/// swapped pair cannot compile.
struct argument_member {
    std::string_view arguments;
    std::string_view key;
};

/// The string value of one JSON object member, or empty when the arguments
/// are not an object holding a string there.
/// @param argument Read-only argument_member borrowed for the call.
/// @return UTF-8 text produced by the call.
/// @throws std::bad_alloc or std::exception when allocating or when parsing
///         fails.
std::string string_argument(const argument_member &argument) {
    const json parsed =
        json::parse(std::string(argument.arguments), nullptr, false);

    if (parsed.is_discarded() || !parsed.is_object()) {
        return {};
    }

    const auto found = parsed.find(argument.key);

    if (found == parsed.end() || !found->is_string()) {
        return {};
    }

    return found->get<std::string>();
}

std::optional<std::uint32_t> uint_argument(const argument_member &argument) {
    const json parsed =
        json::parse(std::string(argument.arguments), nullptr, false);

    if (parsed.is_discarded() || !parsed.is_object()) {
        return {};
    }

    const auto found = parsed.find(argument.key);

    if (found == parsed.end() || !found->is_number_integer()) {
        return {};
    }

    if (found->is_number_unsigned()) {
        const std::uint64_t value = found->get<std::uint64_t>();

        if (value == 0U || value > std::numeric_limits<std::uint32_t>::max()) {
            return {};
        }

        return static_cast<std::uint32_t>(value);
    }

    const std::int64_t value = found->get<std::int64_t>();

    if (value <= 0 ||
        std::cmp_greater(value, std::numeric_limits<std::uint32_t>::max())) {
        return {};
    }

    return static_cast<std::uint32_t>(value);
}
} // namespace

std::string bot_tool_argument(std::string_view arguments,
                              std::string_view name) {
    return string_argument({.arguments = arguments, .key = name});
}

std::optional<std::uint32_t> bot_tool_uint_argument(std::string_view arguments,
                                                    std::string_view name) {
    return uint_argument({.arguments = arguments, .key = name});
}

bot_action
bot_apply_tool_calls(const std::vector<engine::online::chat_tool_call> &calls,
                     const data::map &map_data, std::int32_t scene,
                     const bot_repertoire &repertoire) {
    return tool_call_applier(map_data, scene, repertoire).apply(calls);
}

std::vector<std::int32_t> bot_path_to_scene(const data::map &map_data,
                                            std::int32_t from,
                                            std::int32_t to) {
    const std::size_t count = map_data.scenes.size();

    if (from < 0 || to < 0 || from == to ||
        std::cmp_greater_equal(from, count) ||
        std::cmp_greater_equal(to, count)) {
        return {};
    }

    std::vector<std::int32_t> parent(count, -1);
    std::vector<bool> visited(count, false);
    std::vector<std::int32_t> queue;
    queue.reserve(count);
    queue.push_back(from);
    visited.at(static_cast<std::size_t>(from)) = true;

    for (std::size_t head = 0;
         head < queue.size() && !visited.at(static_cast<std::size_t>(to));
         ++head) {
        const auto current = static_cast<std::size_t>(queue.at(head));

        for (int next : map_data.scenes.at(current).adjacent) {
            if (next < 0 || std::cmp_greater_equal(next, count)) {
                continue;
            }

            const auto neighbor = static_cast<std::size_t>(next);

            if (visited.at(neighbor)) {
                continue;
            }

            visited.at(neighbor) = true;
            parent.at(neighbor) = static_cast<std::int32_t>(current);
            queue.push_back(next);
        }
    }

    if (!visited.at(static_cast<std::size_t>(to))) {
        return {};
    }

    std::vector<std::int32_t> path;

    for (std::int32_t step = to; step != from;
         step = parent.at(static_cast<std::size_t>(step))) {
        path.push_back(step);
    }

    std::ranges::reverse(path);

    return path;
}
} // namespace manotete::game::net
