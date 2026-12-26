#ifndef MANOTETE_TESTS_TEST_SERVER_ADDRESS_INTERNAL_TYPES_H
#define MANOTETE_TESTS_TEST_SERVER_ADDRESS_INTERNAL_TYPES_H

#include <cstdint>
#include <string>

namespace manotete::tests::detail {
struct parsed_address {
    std::string host;
    std::uint16_t port = 0;
    bool valid = false;
};
} // namespace manotete::tests::detail

#endif // MANOTETE_TESTS_TEST_SERVER_ADDRESS_INTERNAL_TYPES_H
