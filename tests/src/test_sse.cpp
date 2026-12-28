#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/online/sse.h"

namespace {
struct feed_case {
    std::string_view bytes;
    std::string_view data;
};

using manotete::engine::online::sse_data_limit_bytes;
using manotete::engine::online::sse_decoder;
using manotete::engine::online::sse_event;
using manotete::engine::online::sse_line_limit_bytes;

class sse_fixture {
  public:
    static std::vector<sse_event> feed(sse_decoder &decoder,
                                       std::string_view bytes) {
        std::vector<sse_event> events;
        decoder.feed(bytes, events);
        return events;
    }

    static std::vector<sse_event> feed_byte_by_byte(sse_decoder &decoder,
                                                    std::string_view bytes) {
        std::vector<sse_event> events;

        while (!bytes.empty()) {
            decoder.feed(bytes.substr(0, 1), events);
            bytes.remove_prefix(1);
        }

        return events;
    }
};

void check_one(sse_decoder &decoder, const feed_case &expect,
               std::string_view event = {}) {
    const std::vector<sse_event> events =
        sse_fixture::feed(decoder, expect.bytes);

    REQUIRE(events.size() == 1);
    REQUIRE(events.at(0).event == event);
    REQUIRE(events.at(0).data == expect.data);
}
} // namespace

TEST_CASE("sse_feed dispatches complete events", "[sse]") {
    SECTION("one event carries its data and its optional event field") {
        sse_decoder decoder;

        check_one(decoder, {.bytes = "data:hello\n\n", .data = "hello"});

        check_one(
            decoder,
            {.bytes = "event: result\ndata:{\"a\":1}\n\n", .data = "{\"a\":1}"},
            "result");
    }

    SECTION("multiple events in one feed") {
        sse_decoder decoder;

        const std::vector<sse_event> events =
            sse_fixture::feed(decoder, "data:a\n\ndata:b\n\n");

        REQUIRE(events.size() == 2);
        REQUIRE(events.at(0).data == "a");
        REQUIRE(events.at(1).data == "b");
    }

    SECTION("bytes split at arbitrary boundaries") {
        sse_decoder decoder;

        const std::vector<sse_event> events = sse_fixture::feed_byte_by_byte(
            decoder, "id:1\nevent:result\ndata:xyz\n\n");

        REQUIRE(events.size() == 1);
        REQUIRE(events.at(0).event == "result");
        REQUIRE(events.at(0).data == "xyz");
    }

    SECTION("crlf and lone carriage return line breaks") {
        sse_decoder decoder;

        check_one(decoder,
                  {.bytes = "data:a\r\ndata:b\rdata:c\n\n", .data = "a\nb\nc"});
    }

    SECTION("crlf split across feeds") {
        sse_decoder decoder;
        REQUIRE(sse_fixture::feed(decoder, "data:a\r").empty());
        check_one(decoder, {.bytes = "\ndata:b\n\n", .data = "a\nb"});
    }

    SECTION("multi-line data joins with newlines") {
        sse_decoder decoder;
        check_one(decoder, {.bytes = "data:\ndata:x\n\n", .data = "\nx"});
    }

    SECTION("comment lines are ignored") {
        sse_decoder decoder;
        REQUIRE(sse_fixture::feed(decoder, ":keep-alive\n\n").empty());
        check_one(decoder, {.bytes = ":note\ndata:ok\n\n", .data = "ok"});
    }

    SECTION("unknown fields are ignored") {
        sse_decoder decoder;

        check_one(decoder,
                  {.bytes = "id:7\ndata:payload\n\n", .data = "payload"});
    }

    SECTION("incomplete trailing lines are not dispatched") {
        sse_decoder decoder;

        REQUIRE(
            sse_fixture::feed(decoder, "event:result\ndata:pending\n").empty());

        check_one(decoder, {.bytes = "\n", .data = "pending"}, "result");
    }

    SECTION("incomplete data split across many feeds") {
        sse_decoder decoder;
        REQUIRE(sse_fixture::feed(decoder, "data:he").empty());
        REQUIRE(sse_fixture::feed(decoder, "llo").empty());
        check_one(decoder, {.bytes = "\n\n", .data = "hello"});
    }
}

TEST_CASE("sse_feed refuses an oversized line or event", "[sse]") {
    SECTION("an unterminated line beyond the line cap fails the decoder") {
        sse_decoder decoder;

        const std::string oversized(sse_line_limit_bytes + 1, 'x');

        REQUIRE(sse_fixture::feed(decoder, oversized).empty());
        REQUIRE(decoder.overflowed);
        REQUIRE(decoder.line.empty());

        REQUIRE(sse_fixture::feed(decoder, "\n\n").empty());
        REQUIRE(decoder.overflowed);
    }

    SECTION("a data payload beyond the event cap fails the decoder") {
        sse_decoder decoder;

        std::string oversized = "data:";

        oversized.append(sse_data_limit_bytes, 'y');
        oversized.append("\n");

        REQUIRE(sse_fixture::feed(decoder, oversized).empty());
        REQUIRE(decoder.overflowed);
        REQUIRE_FALSE(decoder.has_data);
    }

    SECTION("data spread over several lines exactly at the event cap passes") {
        sse_decoder decoder;

        // Five lines whose four joining newlines bring the payload to exactly
        // the cap; every line stays well under the line cap.
        const std::size_t chunk = ((sse_data_limit_bytes - 4) / 5) + 1;
        const std::size_t lines = 5;

        std::string stream;
        std::size_t placed = 0;

        for (std::size_t index = 0; index < lines; ++index) {
            const std::size_t take =
                index + 1 == lines ? sse_data_limit_bytes - 4 - placed : chunk;

            stream.append("data:");
            stream.append(take, 'z');
            stream.append("\n");
            placed += take;
        }

        stream.append("\n");

        const std::vector<sse_event> events =
            sse_fixture::feed(decoder, stream);

        REQUIRE_FALSE(decoder.overflowed);
        REQUIRE(events.size() == 1);

        REQUIRE(events.at(0).data.size() == sse_data_limit_bytes);
    }
}
