#ifndef MANOTETE_TESTS_TEST_I18N_H
#define MANOTETE_TESTS_TEST_I18N_H

#include <string>
#include <string_view>

namespace manotete::tests {
/** The text of `key` in the language the tests run under. */
std::string localized(std::string_view key);

/** The localized text of `key` with `name` filled into its placeholder. */
std::string message_named(std::string_view key, const std::string &name);
} // namespace manotete::tests

#endif // MANOTETE_TESTS_TEST_I18N_H
