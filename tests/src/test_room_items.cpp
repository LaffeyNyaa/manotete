#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/i18n/locale.h"
#include "manotete/game/item/item.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/wire_writer.h"
#include "manotete/game/play/room.h"

namespace {
namespace item = manotete::game::item;
namespace net = manotete::game::net;
namespace play = manotete::game::play;
namespace i18n = manotete::engine::i18n;

item::definition sample_item(std::uint32_t id, item::location where) {
    item::definition value;
    value.id = id;
    value.name = "Key";
    value.description = "Opens the door.";
    value.has_image = true;
    value.image_hash.fill(7U);
    value.image_size = 512U;
    value.where = std::move(where);
    return value;
}
} // namespace

TEST_CASE("item holders match unique roles and player identities", "[item]") {
    const item::location player = item::location::at_player(
        {.uuid = "uuid-1", .nickname = "Nick", .character_name = "Aki"});

    const item::location role =
        item::location::at_role({.character_id = "chara-1", .name = "Aki"});

    const item::location scene = item::location::at_scene(0);

    const item::holder_identity local = {
        .uuid = "uuid-1",
        .nickname = "Other",
        .character_id = "chara-1",
        .character_name = "Aki",
    };

    REQUIRE(item::held_by(player, local));
    REQUIRE(item::held_by(role, local));
    REQUIRE_FALSE(item::held_by(scene, local));

    const item::holder_identity remote = {
        .uuid = {},
        .nickname = "Nick",
        .character_id = "chara-2",
        .character_name = "Aki",
    };

    REQUIRE(item::held_by(player, remote));
    REQUIRE_FALSE(item::held_by(role, remote));

    const std::array items{
        sample_item(1U, item::location::at_player({
                            .uuid = "uuid-1",
                            .nickname = "Nick",
                            .character_name = "Aki",
                        })),
        sample_item(2U, item::location::at_role(
                            {.character_id = "chara-1", .name = "Aki"})),
        sample_item(3U, item::location::at_scene(0)),
    };

    const std::vector<std::size_t> held =
        item::held_indices(std::span<const item::definition>(items), local);

    REQUIRE(held == std::vector<std::size_t>{0U, 1U});
}

TEST_CASE("room item events draw cards and speakerless system lines",
          "[item]") {
    play::room room;
    room.self_id = 1U;
    room.map.scenes.resize(2U);

    play::player self;
    self.info.id = 1U;
    self.info.scene = 0;
    self.info.in_game = 1U;
    net::wire_writer{self.info.nickname}.copy("Nick");
    net::wire_writer{self.info.character_id}.copy("chara-1");
    net::wire_writer{self.info.character_name}.copy("Aki");
    room.players.push_back(self);

    std::vector<item::definition> items;

    items.push_back(sample_item(5U, item::location::at_player({
                                        .uuid = "uuid-1",
                                        .nickname = "Nick",
                                        .character_name = "Aki",
                                    })));

    items.push_back(sample_item(
        6U,
        item::location::at_role({.character_id = "chara-1", .name = "Aki"})));

    items.push_back(sample_item(7U, item::location::at_scene(0)));
    play::room::apply_item_list(room, std::move(items));
    REQUIRE(room.items.size() == 3U);

    const std::vector<std::size_t> held = room.held_items(1U, "uuid-1");
    REQUIRE(held == std::vector<std::size_t>{0U, 1U});

    item::action_event show;
    show.kind = item::action_kind::Show;
    show.view = item::action_view::Room;
    show.actor_name = "Aki";
    show.item_name = "Key";
    show.item_description = "Opens the door.";
    show.scene = 0;
    show.has_image = true;
    show.image_hash.fill(9U);
    show.image_size = 1234U;

    i18n::locale::set_language("en");
    play::room::handle_item_event(room, show);
    REQUIRE(room.item_display.active);
    REQUIRE(room.item_display.item_name == "Key");
    REQUIRE(room.item_display.image_size == 1234U);
    REQUIRE(room.dialog_text == "Aki showed Key.\nOpens the door.");
    REQUIRE(room.dialog_speaker_name.empty());
    REQUIRE(room.history.size() == 1U);
    REQUIRE(room.history.back().name.empty());
    REQUIRE(room.item_display_generation == 1U);

    item::action_event elsewhere = show;
    elsewhere.scene = 1;
    play::room::handle_item_event(room, elsewhere);
    REQUIRE(room.history.size() == 1U);
    REQUIRE(room.item_display_generation == 1U);

    room.item_display.start_ticks = 100U;
    REQUIRE(play::room::item_show_progress(room, 100U) == 0.0F);
    REQUIRE(play::room::item_show_progress(room, 2100U) == 0.5F);
    REQUIRE(play::room::item_show_progress(room, 10000U) == 1.0F);

    item::action_event drop;
    drop.kind = item::action_kind::Drop;
    drop.view = item::action_view::Actor;
    drop.scene = 0;
    play::room::handle_item_event(room, drop);
    REQUIRE(room.history.size() == 2U);
    REQUIRE(room.dialog_text == "You dropped the item here");

    play::room::apply_item_delete(room, 5U);
    REQUIRE(room.items.size() == 2U);

    REQUIRE(std::ranges::none_of(room.items, [](const item::definition &entry) {
        return entry.id == 5U;
    }));
}
