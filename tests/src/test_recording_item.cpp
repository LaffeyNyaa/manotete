#include <array>
#include <cstdint>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/i18n/locale.h"
#include "manotete/game/item/item.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/wire_writer.h"
#include "manotete/game/play/room.h"
#include "manotete/game/recording/definition.h"
#include "manotete/game/recording/event.h"
#include "manotete/game/recording/replay_state.h"

namespace {
namespace item = manotete::game::item;
namespace net = manotete::game::net;
namespace play = manotete::game::play;
namespace recording = manotete::game::recording;
namespace i18n = manotete::engine::i18n;

recording::event round_trip(const recording::event &value) {
    recording::event decoded;
    REQUIRE(recording::event::decode(recording::encode_event(value), decoded));
    return decoded;
}

recording::event show_event(std::int32_t scene) {
    recording::event value;
    value.time_ms = 900;
    value.kind = recording::event_kind::Item;

    net::message_item_event &message = value.item;
    message.actor = 3;
    message.item = 42;
    message.target = 8;
    message.scene = scene;
    message.image_size = 2048;
    message.kind = static_cast<std::uint8_t>(item::action_kind::Show);
    message.view = static_cast<std::uint8_t>(item::action_view::Room);
    message.found = 1;
    message.has_image = 1;
    message.image_hash.fill(0xAB);
    net::wire_writer{message.item_name}.copy("Key");
    net::wire_writer{message.item_description}.copy("Opens the door.");
    net::wire_writer{message.actor_name}.copy("Aki");
    net::wire_writer{message.actor_nickname}.copy("Nick");
    net::wire_writer{message.target_name}.copy("Nick");
    return value;
}
} // namespace

TEST_CASE("journal item events round trip and replay as room outcomes",
          "[recording][item]") {
    SECTION("an item outcome round trips every field") {
        const recording::event decoded = round_trip(show_event(1));

        REQUIRE(decoded.kind == recording::event_kind::Item);
        REQUIRE(decoded.time_ms == 900);
        REQUIRE(decoded.item.actor == 3);
        REQUIRE(decoded.item.item == 42);
        REQUIRE(decoded.item.target == 8);
        REQUIRE(decoded.item.scene == 1);
        REQUIRE(decoded.item.image_size == 2048);
        REQUIRE(decoded.item.kind == 0);
        REQUIRE(decoded.item.view == 0);
        REQUIRE(decoded.item.found == 1);
        REQUIRE(decoded.item.has_image == 1);

        std::array<std::uint8_t, item::hash_size> expected_hash{};
        expected_hash.fill(0xAB);

        REQUIRE(decoded.item.image_hash == expected_hash);
        REQUIRE(std::string(net::wire_text(decoded.item.item_name)) == "Key");

        REQUIRE(std::string(net::wire_text(decoded.item.item_description)) ==
                "Opens the door.");

        REQUIRE(std::string(net::wire_text(decoded.item.actor_name)) == "Aki");

        REQUIRE(std::string(net::wire_text(decoded.item.actor_nickname)) ==
                "Nick");

        REQUIRE(std::string(net::wire_text(decoded.item.target_name)) ==
                "Nick");
    }

    SECTION("an outcome recorded before nicknames decodes with an empty one") {
        std::string line = recording::encode_event(show_event(0));
        const std::string field = R"("actor_nickname":"Nick",)";
        const std::size_t at = line.find(field);
        REQUIRE(at != std::string::npos);
        line.erase(at, field.size());

        recording::event decoded;
        REQUIRE(recording::event::decode(line, decoded));

        REQUIRE(
            std::string(net::wire_text(decoded.item.actor_nickname)).empty());

        REQUIRE(std::string(net::wire_text(decoded.item.actor_name)) == "Aki");
    }

    SECTION("an outcome without an image carries no hash") {
        recording::event value = show_event(0);
        value.item.has_image = 0;

        const recording::event decoded = round_trip(value);

        REQUIRE_FALSE(decoded.item.has_image);

        REQUIRE(decoded.item.image_hash ==
                std::array<std::uint8_t, item::hash_size>{});
    }

    SECTION("replaying an outcome rebuilds the dialog and the card") {
        i18n::locale::set_language("en");

        play::room room;
        room.map.scenes.resize(2U);
        room.listener_scene = 0;

        recording::replay_cursor cursor;

        recording::replay_state::apply_event(room, show_event(0), {}, {},
                                             cursor);

        REQUIRE(room.item_display.active);
        REQUIRE(room.item_display.item_name == "Key");
        REQUIRE(room.item_display.image_size == 2048);
        REQUIRE(room.dialog_text == "Nick (Aki) showed Key.\nOpens the door.");
        REQUIRE(room.history.size() == 1U);
        REQUIRE(room.history.back().name.empty());
        REQUIRE(cursor.dialog_time_ms == 900);

        recording::event elsewhere = show_event(1);
        elsewhere.time_ms = 1200;

        recording::replay_state::apply_event(room, elsewhere, {}, {}, cursor);

        REQUIRE(room.history.size() == 1U);
        REQUIRE(cursor.dialog_time_ms == 900);
    }

    SECTION("an item image resolves inside the recording package") {
        std::array<std::uint8_t, item::hash_size> hash{};
        hash.fill(1);

        const std::string rel = item::image_rel(hash);

        REQUIRE(rel.starts_with("item/item-"));

        const std::string path =
            recording::definition::asset_path("/recordings/run", rel);

        REQUIRE(path.starts_with("/recordings/run/assets/item/item-"));
        REQUIRE(path.ends_with(".webp"));
    }
}
