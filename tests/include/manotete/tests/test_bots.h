#ifndef MANOTETE_TESTS_TEST_BOTS_H
#define MANOTETE_TESTS_TEST_BOTS_H

#include <string>

#include "manotete/engine/online/chat.h"

namespace manotete::tests {
/// A tool call carrying only the name and arguments the bot brain reads.
manotete::engine::online::chat_tool_call tool_call(std::string name,
                                                   std::string arguments);
} // namespace manotete::tests

#endif // MANOTETE_TESTS_TEST_BOTS_H
