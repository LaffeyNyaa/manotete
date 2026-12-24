#include <cstddef>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "manotete/game/net/session.h"
#include "manotete/game/play/music.h"
#include "manotete/game/play/music_arbitrator.h"

namespace {
using namespace manotete::game;
} // namespace

TEST_CASE("music resolves, orders and is owned", "[music]") {
    SECTION("the global playlist keeps map order and skips local tracks") {
        net::session_map map;

        for (const auto &entry : {
                 std::pair{"global-a", true},
                 {"scene-only", false},
                 {"global-b", true},
             }) {
            net::session_music music;
            music.id = entry.first;
            music.global = entry.second;
            music.path = "cached.mp3";
            map.musics.push_back(music);
        }

        const std::vector<std::size_t> playlist = play::global_playlist(map);
        REQUIRE(playlist.size() == 2);
        REQUIRE(map.musics.at(playlist.at(0)).id == "global-a");
    }

    SECTION("scene music resolves by stable id and needs a file") {
        net::session_map map;
        net::session_music music;
        music.id = "theme";
        music.path = "cached.mp3";
        map.musics.push_back(music);
        map.scenes.resize(2);
        map.scenes.at(0).music_id = "theme";
        const auto theme = play::track_for_scene(map, 0);
        REQUIRE((theme && *theme == 0));
        REQUIRE(!play::track_for_scene(map, -1));
        map.musics.at(0).path.clear();
        REQUIRE(!play::track_for_scene(map, 0));
    }

    SECTION("ownership passes to the newest claimer") {
        const int backdrop = 0;
        const int preview = 0;
        play::music_arbitrator arbitrator;
        arbitrator.claim(&backdrop);
        arbitrator.claim(&preview);
        REQUIRE_FALSE(arbitrator.owned_by(&backdrop));
        REQUIRE(arbitrator.owned_by(&preview));
        arbitrator.claim(nullptr);
    }
}
