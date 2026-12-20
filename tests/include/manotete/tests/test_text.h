#ifndef MANOTETE_TESTS_TEST_TEXT_H
#define MANOTETE_TESTS_TEST_TEXT_H

#include <cstddef>
#include <string>
#include <string_view>

namespace manotete::tests {
/// `unit` repeated `count` times, for building oversized inputs.
std::string repeated(std::string_view unit, std::size_t count);
} // namespace manotete::tests

#endif // MANOTETE_TESTS_TEST_TEXT_H
