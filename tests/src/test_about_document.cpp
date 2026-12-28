#include <cstddef>
#include <string>
#include <string_view>

#include <catch2/catch_test_macros.hpp>

#include "manotete/game/about/document.h"
#include "manotete/game/about/embedded_documents.h"

namespace {
using manotete::game::about::embedded_documents;
using manotete::game::about::embedded_license_present;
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

    SECTION("embedded documents round-trip out of the compressed arena") {
        REQUIRE(embedded_license_present("LICENSE.txt"));
        REQUIRE_FALSE(embedded_license_present("nope.txt"));

        const std::string_view license =
            embedded_documents::license_text("LICENSE.txt");

        const std::size_t title = license.find_first_not_of(' ');

        REQUIRE(license.substr(title).starts_with(
            "GNU AFFERO GENERAL PUBLIC LICENSE"));

        REQUIRE(license.size() > 10000);

        const std::string_view offer =
            embedded_documents::license_text("SOURCE_OFFER.md");

        REQUIRE(offer.starts_with("# Source Offer"));

        REQUIRE(embedded_documents::license_text("nope.txt").empty());
    }
}
