#include <cstddef>
#include <utility>

#include <catch2/catch_test_macros.hpp>

#include "manotete/game/net/session.h"
#include "manotete/game/play/music.h"

namespace {

using namespace manotete::game;

} // namespace

TEST_CASE("global playlist keeps map order and skips local tracks", "[music]") {
    net::session_map map;

    for (const auto &entry : {std::pair{"global-a", true},
                              {"scene-only", false},
                              {"global-b", true}}) {
        net::session_music music;
        music.id = entry.first;
        music.global = entry.second;
        music.path = "cached.mp3";
        map.musics.push_back(music);
    }

    const std::vector<std::size_t> playlist = play::global_playlist(map);
    REQUIRE(playlist.size() == 2);
    REQUIRE(map.musics[playlist[0]].id == "global-a");
    REQUIRE(map.musics[playlist[1]].id == "global-b");
}

TEST_CASE("scene music resolves by stable id", "[music]") {
    net::session_map map;
    net::session_music music;
    music.id = "theme";
    music.path = "cached.mp3";
    map.musics.push_back(music);
    map.scenes.resize(2);
    map.scenes[0].music_id = "theme";
    map.scenes[1].music_id = "missing";
    REQUIRE(play::track_for_scene(map, 0) == 0);
    REQUIRE(play::track_for_scene(map, 1) == SIZE_MAX);
    REQUIRE(play::track_for_scene(map, -1) == SIZE_MAX);
    map.musics[0].path.clear();
    REQUIRE(play::track_for_scene(map, 0) == SIZE_MAX);
}

TEST_CASE("music ownership passes to the newest claimer", "[music]") {
    const int backdrop = 0;
    const int preview = 0;
    play::claim_music(&backdrop);
    REQUIRE(play::music_owned_by(&backdrop));
    REQUIRE_FALSE(play::music_owned_by(&preview));
    play::claim_music(&preview);
    REQUIRE(play::music_owned_by(&preview));
    REQUIRE_FALSE(play::music_owned_by(&backdrop));
    play::claim_music(nullptr);
    REQUIRE_FALSE(play::music_owned_by(&backdrop));
    REQUIRE_FALSE(play::music_owned_by(&preview));
}
