#include "manotete/tests/test_recording.h"

#include <string_view>

#include <catch2/catch_test_macros.hpp>

#include "manotete/game/net/protocol.h"
#include "manotete/game/recording/event.h"
#include "manotete/game/recording/paths.h"

namespace manotete::tests {
manotete::game::recording::manifest sample_manifest() {
    manotete::game::recording::manifest value;
    value.format_version = manotete::game::recording::format_version;

    value.protocol_version =
        static_cast<int>(manotete::game::net::protocol_version);

    value.name = "session";
    value.room_name = "room one";
    value.map_id = "map_001";
    value.map_name = "Sunset Hall";
    value.start_ms = 1700000000123;
    value.end_ms = 1700000045123;
    value.duration_ms = 45000;
    value.thumbnail = "maps/map_001/thumbnail.webp";
    value.voice_synthesis = true;
    value.recovered = true;
    return value;
}

manotete::game::recording::event decode_event(std::string_view text) {
    manotete::game::recording::event value;
    REQUIRE(manotete::game::recording::event::decode(text, value));
    return value;
}
} // namespace manotete::tests
