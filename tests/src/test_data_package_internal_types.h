#ifndef MANOTETE_TESTS_TEST_DATA_PACKAGE_INTERNAL_TYPES_H
#define MANOTETE_TESTS_TEST_DATA_PACKAGE_INTERNAL_TYPES_H

#include <string>

namespace manotete::tests::detail {
/// Which stored map the fixture exports: its store directory and display name.
/// Bundled because a store path and a map name are plain strings a call could
/// trade without any type error.
struct level_ref {
    std::string directory;
    std::string name;
};
} // namespace manotete::tests::detail

#endif // MANOTETE_TESTS_TEST_DATA_PACKAGE_INTERNAL_TYPES_H
