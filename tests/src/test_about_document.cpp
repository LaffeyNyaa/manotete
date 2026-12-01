#include "mano/game/about/document.h"

#include <catch2/catch_test_macros.hpp>

#include <string>

namespace {

using mano::game::about::format_license;
using mano::game::about::format_markdown;

} // namespace

TEST_CASE("license text rejoins hard wraps and splits paragraphs") {
    const std::string text = "first line\nsecond line\n\nnew paragraph\n";

    REQUIRE(format_license(text) == "first line second line\n\nnew paragraph");
}

TEST_CASE("license text folds typographic symbols to ASCII") {
    REQUIRE(format_license("Copyright \u00A9 2026") == "Copyright (c) 2026");

    REQUIRE(format_license("a \u2014 b") == "a  -  b");

    REQUIRE(format_license("x\u2603y") == "xy");
}

TEST_CASE("license text keeps separator lines apart") {
    REQUIRE(format_license("one\n-----\ntwo") == "one\n\n-----\n\ntwo");
}

TEST_CASE("markdown document folds to plain prose") {
    const std::string text =
        "# Title\n"
        "\n"
        "A paragraph\n"
        "wrapped over two lines.\n"
        "\n"
        "## 1. Section\n"
        "\n"
        "- first item\n"
        "- second `item`\n"
        "\n"
        "> Written offer\n"
        "> continues here.\n"
        "\n"
        "See [the notices](THIRD-PARTY-NOTICES.md) and **bold** text.\n";

    REQUIRE(format_markdown(text) == "Title\n\n"
                                     "A paragraph wrapped over two lines.\n\n"
                                     "1. Section\n\n"
                                     "- first item\n\n"
                                     "- second item\n\n"
                                     "Written offer continues here.\n\n"
                                     "See the notices and bold text.");
}

TEST_CASE("markdown link keeps a web address but not a repository path") {
    const std::string text = "Read [the cards](https://example.com/x) now.";

    REQUIRE(format_markdown(text) ==
            "Read the cards (https://example.com/x) now.");
}

TEST_CASE("markdown document folds a section sign to ASCII") {
    REQUIRE(format_markdown("LGPL-2.0 \u00A76 allows that.") ==
            "LGPL-2.0 Sec. 6 allows that.");
}
