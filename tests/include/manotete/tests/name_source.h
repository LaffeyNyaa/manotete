#ifndef MANOTETE_TESTS_NAME_SOURCE_H
#define MANOTETE_TESTS_NAME_SOURCE_H

#include <random>

namespace manotete::tests::detail {
/// The engine behind the unique directory names, held in a state class so the
/// suite's shared process keeps one seeded source instead of a bare static.
class name_source {
  public:
    static name_source &instance();
    int next();

  private:
    name_source();

    std::mt19937 rng_;
};
} // namespace manotete::tests::detail

#endif // MANOTETE_TESTS_NAME_SOURCE_H
