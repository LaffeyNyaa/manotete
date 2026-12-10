#include <string>

#include <catch2/catch_test_macros.hpp>

#include "manotete/game/about/document.h"

namespace {

using manotete::game::about::format_license;
using manotete::game::about::format_markdown;

} // namespace

TEST_CASE("about documents fold license text and markdown to plain prose") {
    SECTION("license text folds into paragraphs and ASCII") {
        REQUIRE(format_license("first line\nsecond line\n\nnew paragraph\n") ==
                "first line second line\n\nnew paragraph");

        REQUIRE(format_license("Copyright \u00A9 2026") ==
                "Copyright (c) 2026");

        REQUIRE(format_license("a \u2014 b") == "a  -  b");
        REQUIRE(format_license("x\u2603y") == "xy");
        REQUIRE(format_license("one\n-----\ntwo") == "one\n\n-----\n\ntwo");
    }

    SECTION("markdown document folds to plain prose") {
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
            "See [the notices](THIRD_PARTY_NOTICES.md) and **bold** text.\n";

        REQUIRE(format_markdown(text) ==
                "Title\n\n"
                "A paragraph wrapped over two lines.\n\n"
                "1. Section\n\n"
                "- first item\n\n"
                "- second item\n\n"
                "Written offer continues here.\n\n"
                "See the notices and bold text.");

        REQUIRE(
            format_markdown("Read [the cards](https://example.com/x) now.") ==
            "Read the cards (https://example.com/x) now.");

        REQUIRE(format_markdown("LGPL-2.0 \u00A76 allows that.") ==
                "LGPL-2.0 Sec. 6 allows that.");
    }
}
