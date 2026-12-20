#include "manotete/tests/test_bots.h"

#include <utility>

namespace manotete::tests {
manotete::engine::online::chat_tool_call tool_call(std::string name,
                                                   std::string arguments) {
    manotete::engine::online::chat_tool_call result;
    result.name = std::move(name);
    result.arguments = std::move(arguments);
    return result;
}
} // namespace manotete::tests
