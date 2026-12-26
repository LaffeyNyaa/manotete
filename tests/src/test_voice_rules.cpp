#include <cstdint>
#include <optional>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/media/voice_reverb.h"
#include "manotete/game/play/voice_rules.h"

namespace {
using manotete::engine::media::reverb_send;
using manotete::engine::media::voice_acoustics;
using manotete::engine::media::voice_listener;
using manotete::engine::media::voice_pose;
using manotete::game::play::pack_voice_context;
using manotete::game::play::select_reverb;
using manotete::game::play::unpack_voice_context;
using manotete::game::play::voice_acoustics_for;
using manotete::game::play::voice_context;
} // namespace

TEST_CASE("the voice rule chooses a send from two scenes", "[voice_reverb]") {
    SECTION("a voice in its own echoing scene goes indoor") {
        REQUIRE(select_reverb({0, true}, {0, true}) == reverb_send::Indoor);
        REQUIRE(select_reverb({0, true}, {0, false}) == reverb_send::Indoor);
    }

    SECTION("a dry source stays dry even in an echoing listener scene") {
        REQUIRE(select_reverb({0, false}, {0, true}) == reverb_send::Dry);
        REQUIRE(select_reverb({0, false}, {0, false}) == reverb_send::Dry);
    }

    SECTION("a voice through a wall keeps the speaking scene's echo") {
        REQUIRE(select_reverb({1, true}, {0, false}) ==
                reverb_send::WallIndoor);

        REQUIRE(select_reverb({1, false}, {0, true}) == reverb_send::Wall);
    }

    SECTION("an unknown scene on either side stays dry") {
        REQUIRE(select_reverb({std::nullopt, true}, {0, true}) ==
                reverb_send::Dry);

        REQUIRE(select_reverb({1, true}, {std::nullopt, true}) ==
                reverb_send::Dry);
    }

    SECTION("the packed token carries the unknown sentinel back") {
        const voice_context unknown = {
            .scene = std::nullopt,
            .indoor_echo = true,
        };

        const std::uint64_t packed = pack_voice_context(unknown);

        REQUIRE(unpack_voice_context(packed).scene == unknown.scene);
        REQUIRE(unpack_voice_context(packed).indoor_echo == true);
    }

    SECTION("a blocked voice loses its gains but not its scene") {
        const voice_pose source = {
            .position = {0.0F, 1.6F, 0.0F},
            .context = pack_voice_context({.scene = 1, .indoor_echo = false}),
        };

        const voice_listener listener = {
            .position = {0.0F, 0.0F, 0.0F},
            .context = pack_voice_context({.scene = 0, .indoor_echo = false}),
        };

        const voice_acoustics through_a_ceiling =
            voice_acoustics_for(source, listener);

        REQUIRE(through_a_ceiling.gains.left == 0.0F);
        REQUIRE(through_a_ceiling.gains.right == 0.0F);
        REQUIRE(through_a_ceiling.send == reverb_send::Wall);
    }
}
