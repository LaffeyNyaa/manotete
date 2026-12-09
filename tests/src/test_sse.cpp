#include <string>
#include <string_view>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/online/sse.h"

namespace {

using manotete::engine::online::sse_decoder;
using manotete::engine::online::sse_event;
using manotete::engine::online::sse_feed;

std::vector<sse_event> feed(sse_decoder &decoder, std::string_view bytes) {
    std::vector<sse_event> events;
    sse_feed(decoder, bytes, events);
    return events;
}

std::vector<sse_event> feed_byte_by_byte(sse_decoder &decoder,
                                         std::string_view bytes) {
    std::vector<sse_event> events;

    while (!bytes.empty()) {
        sse_feed(decoder, bytes.substr(0, 1), events);
        bytes.remove_prefix(1);
    }

    return events;
}

void check_one(sse_decoder &decoder, std::string_view input,
               std::string_view data, std::string_view event = {}) {
    const std::vector<sse_event> events = feed(decoder, input);
    REQUIRE(events.size() == 1);
    REQUIRE(events[0].event == event);
    REQUIRE(events[0].data == data);
}

} // namespace

TEST_CASE("sse_feed dispatches complete events", "[sse]") {
    SECTION("single event") {
        sse_decoder decoder;
        check_one(decoder, "data:hello\n\n", "hello");
    }

    SECTION("event field is captured") {
        sse_decoder decoder;

        check_one(decoder, "event: result\ndata:{\"a\":1}\n\n", "{\"a\":1}",
                  "result");
    }

    SECTION("multiple events in one feed") {
        sse_decoder decoder;

        const std::vector<sse_event> events =
            feed(decoder, "data:a\n\ndata:b\n\n");

        REQUIRE(events.size() == 2);
        REQUIRE(events[0].data == "a");
        REQUIRE(events[1].data == "b");
    }

    SECTION("bytes split at arbitrary boundaries") {
        sse_decoder decoder;

        const std::vector<sse_event> events =
            feed_byte_by_byte(decoder, "id:1\nevent:result\ndata:xyz\n\n");

        REQUIRE(events.size() == 1);
        REQUIRE(events[0].event == "result");
        REQUIRE(events[0].data == "xyz");
    }

    SECTION("crlf and lone carriage return line breaks") {
        sse_decoder decoder;
        check_one(decoder, "data:a\r\ndata:b\rdata:c\n\n", "a\nb\nc");
    }

    SECTION("crlf split across feeds") {
        sse_decoder decoder;
        REQUIRE(feed(decoder, "data:a\r").empty());
        check_one(decoder, "\ndata:b\n\n", "a\nb");
    }

    SECTION("multi-line data joins with newlines") {
        sse_decoder decoder;
        check_one(decoder, "data:\ndata:x\n\n", "\nx");
    }

    SECTION("comment lines are ignored") {
        sse_decoder decoder;
        REQUIRE(feed(decoder, ":keep-alive\n\n").empty());
        check_one(decoder, ":note\ndata:ok\n\n", "ok");
    }

    SECTION("unknown fields are ignored") {
        sse_decoder decoder;
        check_one(decoder, "id:7\ndata:payload\n\n", "payload");
    }

    SECTION("incomplete trailing lines are not dispatched") {
        sse_decoder decoder;
        REQUIRE(feed(decoder, "event:result\ndata:pending\n").empty());
        check_one(decoder, "\n", "pending", "result");
    }

    SECTION("incomplete data split across many feeds") {
        sse_decoder decoder;
        REQUIRE(feed(decoder, "data:he").empty());
        REQUIRE(feed(decoder, "llo").empty());
        check_one(decoder, "\n\n", "hello");
    }
}
