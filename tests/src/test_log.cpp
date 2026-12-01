#include "mano/engine/core/log.h"

#include <catch2/catch_test_macros.hpp>

#include <initializer_list>
#include <string>
#include <string_view>
#include <vector>

namespace {

using mano::engine::core::log_format_lines;
using mano::engine::core::log_level;
using mano::engine::core::log_level_name;

constexpr std::size_t head_length = 26;

} // namespace

TEST_CASE("log levels name their tags", "[log]") {
    REQUIRE(std::string_view(log_level_name(log_level::Info)) == "INFO");
    REQUIRE(std::string_view(log_level_name(log_level::Warning)) == "WARN");
    REQUIRE(std::string_view(log_level_name(log_level::Error)) == "ERROR");
}

TEST_CASE("log lines compose a date, a time and the level tag", "[log]") {
    const std::initializer_list<log_level> levels = {
        log_level::Info, log_level::Warning, log_level::Error};

    for (const log_level level : levels) {
        const std::vector<std::string> lines =
            log_format_lines(level, "shader cache cleared");

        REQUIRE(lines.size() == 1);

        const std::string &line = lines.front();
        const std::string_view tag(log_level_name(level));

        REQUIRE(line.at(0) == '[');
        REQUIRE(line.at(5) == '-');
        REQUIRE(line.at(8) == '-');
        REQUIRE(line.at(11) == ' ');
        REQUIRE(line.at(14) == ':');
        REQUIRE(line.at(17) == ':');
        REQUIRE(line.at(20) == '.');
        REQUIRE(line.at(24) == ']');
        REQUIRE(line.at(head_length) == '[');

        REQUIRE(line.compare(head_length, tag.size() + 2,
                             "[" + std::string(tag) + "]") == 0);

        REQUIRE(line.ends_with("shader cache cleared"));
    }
}

TEST_CASE("log lines split multi-line text into tagged records", "[log]") {
    const std::string_view tag(log_level_name(log_level::Error));
    const std::size_t head_size = head_length + tag.size() + 3;

    const std::vector<std::string> lines =
        log_format_lines(log_level::Error, "first\r\nsecond\n");

    REQUIRE(lines.size() == 2);

    REQUIRE(lines.front().substr(0, head_size) ==
            lines.back().substr(0, head_size));

    REQUIRE(lines.front().substr(head_size) == "first");
    REQUIRE(lines.back().substr(head_size) == "second");
}
