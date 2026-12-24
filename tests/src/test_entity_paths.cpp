#include <string>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "manotete/game/data/entity_paths.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"

namespace {
namespace data = manotete::game::data;

using data::character;
using data::expression;
using data::id_pair;
using data::map;
using data::music_track;
using data::preset;
using data::scene;
using data::script_actor;
using data::script_document;
using data::script_line;
using data::script_scene_entry;

character target_character() {
    character value;
    value.id = "Yuki-neo";
    value.voice = "characters/Yuki/voice.ogg";
    value.persona = "characters/Yuki is a persona sentence, not a path";

    expression moved;
    moved.sprite = "characters/Yuki/smile.webp";

    expression kept;
    kept.sprite = "characters/Rho/smile.webp";

    value.expressions = {moved, kept};

    preset moved_preset;
    moved_preset.voice = "characters/Yuki/preset/good.ogg";

    preset external;
    external.voice = "presets/good.ogg";

    value.presets = {moved_preset, external};

    return value;
}

script_document target_document() {
    script_line spoken;
    spoken.speaker = "Yuki";

    script_actor standing;
    standing.character_id = "Rho";

    spoken.actors = {standing, script_actor{}};

    script_scene_entry entry;
    entry.lines = {spoken, script_line{}};

    script_document value;
    value.id = "Prologue";
    value.map_id = "Campus";
    value.scenes = {entry};

    return value;
}
} // namespace

TEST_CASE("renaming an entity repoints the paths that live under it",
          "[data][entity_paths]") {
    SECTION("a character keeps its own assets under the new folder") {
        character target = target_character();

        data::entity_paths::rewrite_character_paths(
            target, id_pair{"Yuki", "Yuki-neo"});

        REQUIRE(target.voice == "characters/Yuki-neo/voice.ogg");
        REQUIRE(target.id == "Yuki-neo");

        REQUIRE(target.persona ==
                "characters/Yuki is a persona sentence, not a path");

        REQUIRE(target.expressions.at(0).sprite ==
                "characters/Yuki-neo/smile.webp");

        REQUIRE(target.expressions.at(1).sprite == "characters/Rho/smile.webp");

        REQUIRE(target.presets.at(0).voice ==
                "characters/Yuki-neo/preset/good.ogg");

        REQUIRE(target.presets.at(1).voice == "presets/good.ogg");
    }

    SECTION("a map repoints its thumbnail, its scenes and its tracks") {
        map target;
        target.thumbnail = "maps/Campus/card.webp";

        scene hall;
        hall.image = "maps/Campus/hall.webp";

        scene road;
        road.image = "maps/Town/road.webp";

        target.scenes = {hall, road};

        music_track track;
        track.rel = "maps/Campus/bgm.ogg";
        target.musics = {track};

        data::entity_paths::rewrite_map_paths(target,
                                              id_pair{"Campus", "Campus-neo"});

        REQUIRE(target.thumbnail == "maps/Campus-neo/card.webp");
        REQUIRE(target.scenes.at(0).image == "maps/Campus-neo/hall.webp");
        REQUIRE(target.scenes.at(1).image == "maps/Town/road.webp");
        REQUIRE(target.musics.at(0).rel == "maps/Campus-neo/bgm.ogg");
    }

    SECTION("only the voices a script generated move with it") {
        script_line generated;
        generated.voice = "scripts/Prologue/0.ogg";

        script_line borrowed;
        borrowed.voice = "characters/Yuki/voice.ogg";

        script_scene_entry entry;
        entry.lines = {generated, borrowed};

        script_document document;
        document.scenes = {entry};

        data::entity_paths::rewrite_script_voice_paths(
            document, id_pair{"Prologue", "Opening"});

        REQUIRE(document.scenes.at(0).lines.at(0).voice ==
                "scripts/Opening/0.ogg");

        REQUIRE(document.scenes.at(0).lines.at(1).voice ==
                "characters/Yuki/voice.ogg");
    }

    SECTION("a script points at the ids its entities took") {
        script_document document = target_document();

        REQUIRE(data::entity_paths::rewrite_script_references(
            document, {id_pair{"Yuki", "Yuki-neo"}},
            {id_pair{"Campus", "Campus-neo"}}));

        REQUIRE(document.id == "Prologue");
        REQUIRE(document.map_id == "Campus-neo");
        REQUIRE(document.scenes.at(0).lines.at(0).speaker == "Yuki-neo");

        REQUIRE(document.scenes.at(0).lines.at(0).actors.at(0).character_id ==
                "Rho");

        REQUIRE(document.scenes.at(0).lines.at(1).speaker.empty());
    }

    SECTION("an unnamed speaker is skipped, not given a character") {
        script_line anonymous;
        script_scene_entry entry;
        entry.lines = {anonymous};

        script_document document;
        document.scenes = {entry};

        REQUIRE_FALSE(data::entity_paths::rewrite_script_references(
            document, {id_pair{"", "Yuki"}}, {}));

        REQUIRE(document.scenes.at(0).lines.at(0).speaker.empty());
    }
}
