#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/core/hash.h"

TEST_CASE("fnv1a matches its reference vectors and chains", "[core]") {
    using manotete::engine::core::fnv1a;

    REQUIRE(fnv1a("") == 14695981039346656037ULL);
    REQUIRE(fnv1a("foobar") == 0x85944171f73967e8ULL);
    REQUIRE(fnv1a("bar", fnv1a("foo")) == fnv1a("foobar"));
}
