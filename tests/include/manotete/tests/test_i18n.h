#ifndef MANOTETE_TESTS_TEST_I18N_H
#define MANOTETE_TESTS_TEST_I18N_H

#include <string>
#include <string_view>

namespace manotete::tests {
std::string localized(std::string_view key);

std::string message_named(std::string_view key, const std::string &name);
} // namespace manotete::tests

#endif // MANOTETE_TESTS_TEST_I18N_H
