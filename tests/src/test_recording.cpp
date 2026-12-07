#include "mano/tests/test_recording.h"

#include "mano/game/net/protocol.h"
#include "mano/game/recording/paths.h"

namespace mano::tests {

mano::game::recording::manifest sample_manifest() {
    mano::game::recording::manifest value;
    value.format_version = mano::game::recording::format_version;

    value.protocol_version =
        static_cast<int>(mano::game::net::protocol_version);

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

} // namespace mano::tests
