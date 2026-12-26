#include <cstddef>
#include <initializer_list>
#include <string>
#include <string_view>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/core/log.h"

namespace {
using manotete::engine::core::log;
using manotete::engine::core::log_level;

constexpr std::size_t head_length = 26;
} // namespace

TEST_CASE("log lines carry a timestamp and their level tag", "[log]") {
    REQUIRE(log::level_name(log_level::Info) == "INFO");
    REQUIRE(log::level_name(log_level::Warning) == "WARN");
    REQUIRE(log::level_name(log_level::Error) == "ERROR");

    SECTION("a single line starts with the date, the time and its tag") {
        for (const auto level :
             {log_level::Info, log_level::Warning, log_level::Error}) {
            const auto lines = log::format_lines(level, "shader cache cleared");
            REQUIRE(lines.size() == 1);

            const auto &line = lines.front();
            REQUIRE(line.at(0) == '[');
            REQUIRE(line.at(11) == ' ');
            REQUIRE(line.at(24) == ']');

            const std::string_view tag = log::level_name(level);

            REQUIRE(line.compare(head_length, tag.size() + 2,
                                 "[" + std::string(tag) + "]") == 0);

            REQUIRE(line.ends_with("shader cache cleared"));
        }
    }

    SECTION("multi-line text yields one tagged record per line") {
        const std::vector<std::string> lines =
            log::format_lines(log_level::Error, "first\r\nsecond\n");

        REQUIRE(lines.size() == 2);

        const std::size_t head_size =
            head_length + log::level_name(log_level::Error).size() + 3;

        REQUIRE(lines.front().substr(0, head_size) ==
                lines.back().substr(0, head_size));

        REQUIRE(lines.front().substr(head_size) == "first");
        REQUIRE(lines.back().substr(head_size) == "second");
    }
}

TEST_CASE("log records strip terminal control sequences", "[log]") {
    SECTION("an ANSI escape never reaches the record") {
        const auto lines =
            log::format_lines(log_level::Warning, "\x1b[31mred\x1b[0m text");

        REQUIRE(lines.size() == 1);
        REQUIRE(lines.front().find('\x1b') == std::string::npos);
        REQUIRE(lines.front().ends_with("?[31mred?[0m text"));
    }

    SECTION("C0, DEL and C1 bytes are replaced, tab is kept") {
        const auto lines = log::format_lines(log_level::Error, "a\tb"
                                                               "\x01"
                                                               "c"
                                                               "\x7f"
                                                               "d"
                                                               "\xc2\x85"
                                                               "e");

        REQUIRE(lines.size() == 1);
        REQUIRE(lines.front().ends_with("a\tb?c?d?e"));
    }

    SECTION("zero-width and bidi formats are dropped") {
        const auto lines = log::format_lines(log_level::Info,
                                             "he\xe2\x80\x8bllo\xe2\x80\xae!");

        REQUIRE(lines.size() == 1);
        REQUIRE(lines.front().ends_with("hello!"));
    }
}
