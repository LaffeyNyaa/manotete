#include "manotete/tests/name_source.h"

#include <random>

namespace manotete::tests::detail {
name_source &name_source::instance() {
    static name_source source;
    return source;
}

name_source::name_source() : rng_{std::mt19937{std::random_device{}()}} {}

int name_source::next() {
    std::uniform_int_distribution<int> dist(0, 999999);
    return dist(rng_);
}
} // namespace manotete::tests::detail
