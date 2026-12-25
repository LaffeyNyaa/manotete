#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/core/bytes.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/media/image.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/item/item.h"
#include "manotete/game/item/item_image.h"
#include "manotete/game/item/item_labels.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/protocol_wire.h"
#include "manotete/tests/test_temp_dir.h"

namespace {
namespace item = manotete::game::item;
namespace net = manotete::game::net;
namespace i18n = manotete::engine::i18n;
namespace file = manotete::engine::platform::file;

manotete::engine::core::const_byte_span
view(const std::vector<std::uint8_t> &bytes) {
    return std::as_bytes(std::span(bytes));
}

item::definition sample_item(std::uint32_t id, item::location where) {
    item::definition value;
    value.id = id;
    value.name = "Key";
    value.description = "Opens the door.";
    value.has_image = true;
    value.image_hash.fill(7U);
    value.image_size = 5000U;
    value.where = std::move(where);
    return value;
}
} // namespace

TEST_CASE("shared items keep their locations and wire records", "[item]") {
    SECTION("location identities match their complete keys") {
        const item::location scene = item::location::at_scene(3);

        const item::location role =
            item::location::at_role({.character_id = "chara-1", .name = "Aki"});

        const item::location player = item::location::at_player(
            {.uuid = "uuid-1", .nickname = "Nick", .character_name = "Aki"});

        REQUIRE(item::same_location(scene, item::location::at_scene(3)));
        REQUIRE_FALSE(item::same_location(scene, item::location::at_scene(4)));
        REQUIRE(item::same_role_identity(role, "chara-1", "Aki"));
        REQUIRE_FALSE(item::same_role_identity(role, "chara-1", "Other"));
        REQUIRE(item::same_player_identity(player, "uuid-1", "Nick", "Aki"));

        REQUIRE_FALSE(
            item::same_player_identity(player, "uuid-1", "Nick", "Other"));

        REQUIRE_FALSE(item::same_location(role, player));
    }

    SECTION("records and events round-trip with all fields") {
        const std::array locations{
            item::location::at_scene(2),
            item::location::at_role({.character_id = "chara-1", .name = "Aki"}),
            item::location::at_player({
                .uuid = "uuid-1",
                .nickname = "Nick",
                .character_name = "Aki",
            }),
        };

        std::array<net::message_item_record, 3> records{};

        for (std::size_t index = 0; index < locations.size(); ++index) {
            const item::definition source = sample_item(
                static_cast<std::uint32_t>(index + 1U), locations.at(index));

            records.at(index) = net::item_record_message(source);
            REQUIRE(net::item_record_valid(records.at(index)));

            const item::definition back =
                net::item_definition_from(records.at(index));

            REQUIRE(back.id == source.id);
            REQUIRE(back.name == source.name);
            REQUIRE(back.description == source.description);
            REQUIRE(back.has_image);
            REQUIRE(back.image_hash == source.image_hash);
            REQUIRE(back.image_size == source.image_size);
            REQUIRE(item::same_location(back.where, source.where));
        }

        net::message_item_list header;
        header.generation = 9U;
        header.pending = 1U;
        std::vector<std::uint8_t> packet;
        net::protocol_wire::encode_item_list(header, records, packet);

        REQUIRE(packet.size() ==
                sizeof(net::message_item_list) +
                    (records.size() * sizeof(net::message_item_record)));

        net::message_item_list decoded_header;
        std::vector<net::message_item_record> decoded_records;

        REQUIRE(net::protocol_wire::decode_item_list(
            view(packet), decoded_header, decoded_records));

        REQUIRE(decoded_header.generation == 9U);
        REQUIRE(decoded_header.pending == 1U);
        REQUIRE(decoded_header.count == 3U);
        REQUIRE(decoded_records.size() == 3U);
        REQUIRE(net::wire_text(decoded_records.at(2).name) == "Key");

        std::vector<std::uint8_t> truncated = packet;
        truncated.pop_back();

        REQUIRE_FALSE(net::protocol_wire::decode_item_list(
            view(truncated), decoded_header, decoded_records));

        REQUIRE(decoded_records.empty());

        std::vector<std::uint8_t> flood(sizeof(net::message_item_list), 0U);
        const std::uint32_t too_many = 257U;
        const std::span<std::uint8_t> flood_span(flood);

        std::memcpy(flood_span.subspan(4U, sizeof(too_many)).data(), &too_many,
                    sizeof(too_many));

        REQUIRE_FALSE(net::protocol_wire::decode_item_list(
            view(flood), decoded_header, decoded_records));

        net::message_item_record invalid = records.at(0);
        invalid.location_kind = 9U;
        const std::array<net::message_item_record, 1> invalid_records{invalid};
        std::vector<std::uint8_t> invalid_packet;

        net::protocol_wire::encode_item_list(header, invalid_records,
                                             invalid_packet);

        REQUIRE_FALSE(net::protocol_wire::decode_item_list(
            view(invalid_packet), decoded_header, decoded_records));

        item::action_event event;
        event.kind = item::action_kind::Give;
        event.view = item::action_view::Target;
        event.actor = 4U;
        event.item = 7U;
        event.target = 8U;
        event.scene = 3;
        event.actor_name = "Aki";
        event.item_name = "Key";
        event.item_description = "Opens the door.";
        event.target_name = "Bee";
        event.has_image = true;
        event.image_hash.fill(3U);
        event.image_size = 4000U;
        net::message_item_action_request request;
        request.action = static_cast<std::uint8_t>(item::action_kind::Drop);
        REQUIRE(net::item_action_request_valid(request));
        request.action = 9U;
        REQUIRE_FALSE(net::item_action_request_valid(request));
        net::message_item_result result;
        result.reason = static_cast<std::uint8_t>(net::item_error::Capacity);
        REQUIRE(net::item_result_valid(result));
        result.reason = 99U;
        REQUIRE_FALSE(net::item_result_valid(result));

        const net::message_item_event message = net::item_event_message(event);
        REQUIRE(net::item_event_valid(message));
        REQUIRE(net::wire_text(message.item_description) == "Opens the door.");
        const item::action_event back = net::item_event_from(message);
        REQUIRE(back.view == item::action_view::Target);
        REQUIRE(back.actor == 4U);
        REQUIRE(back.target == 8U);
        REQUIRE(back.item_description == "Opens the door.");
        REQUIRE(back.actor_nickname.empty());
        REQUIRE(back.has_image);
        REQUIRE(back.image_hash == event.image_hash);
    }
}

TEST_CASE("item labels render every action perspective", "[item]") {
    item::action_event show;
    show.kind = item::action_kind::Show;
    show.actor_name = "Aki";
    show.item_name = "Key";
    show.item_description = "Opens the door.";
    item::action_event give;
    give.kind = item::action_kind::Give;
    give.actor_name = "Aki";
    give.item_name = "Key";
    give.target_name = "Bee";
    item::action_event target = give;
    target.view = item::action_view::Target;
    item::action_event drop;
    drop.kind = item::action_kind::Drop;
    item::action_event search;
    search.kind = item::action_kind::Search;
    search.item_name = "Key";
    item::action_event empty_search = search;
    empty_search.found = false;

    i18n::locale::set_language("en");
    REQUIRE(item::event_text(show) == "Aki showed Key.\nOpens the door.");
    item::action_event bare_show = show;
    bare_show.item_description.clear();
    REQUIRE(item::event_text(bare_show) == "Aki showed Key.");
    item::action_event nick_show = show;
    nick_show.actor_nickname = "Nick";

    REQUIRE(item::event_text(nick_show) ==
            "Nick (Aki) showed Key.\nOpens the door.");

    item::action_event bare_nick_show = nick_show;
    bare_nick_show.item_description.clear();
    REQUIRE(item::event_text(bare_nick_show) == "Nick (Aki) showed Key.");
    REQUIRE(item::event_text(give) == "You handed Key to Bee");
    REQUIRE(item::event_text(target) == "Aki handed Key to you");
    REQUIRE(item::event_text(drop) == "You dropped the item here");
    REQUIRE(item::event_text(search) == "You found Key.");
    REQUIRE(item::event_text(empty_search) == "You found nothing.");
    REQUIRE(item::location_text(item::location::at_scene(2), {}) == "Scene 2");

    REQUIRE(item::location_text(item::location::at_scene(2), "Gate") ==
            "Scene Gate");

    REQUIRE(item::location_text(item::location::at_role(
                                    {.character_id = "chara-1", .name = "Aki"}),
                                {}) == "Aki (unique role)");

    REQUIRE(item::location_text(
                item::location::at_player({.uuid = "uuid-1",
                                           .nickname = "Nick",
                                           .character_name = "Aki"}),
                {}) == "Nick (Aki)");

    i18n::locale::set_language("zh");
    REQUIRE(item::event_text(show) == "Aki 出示了 Key。\nOpens the door.");
    REQUIRE(item::event_text(bare_show) == "Aki 出示了 Key。");

    REQUIRE(item::event_text(nick_show) ==
            "Nick（Aki） 出示了 Key。\nOpens the door.");

    REQUIRE(item::event_text(bare_nick_show) == "Nick（Aki） 出示了 Key。");
    REQUIRE(item::event_text(give) == "你将 Key 转交给了 Bee");
    REQUIRE(item::event_text(target) == "Aki 将 Key 转交给了你");
    REQUIRE(item::event_text(drop) == "你将物品丢到了这里");
    REQUIRE(item::event_text(search) == "你搜寻到了 Key。");
    REQUIRE(item::event_text(empty_search) == "你什么也没找到。");
    i18n::locale::set_language("en");
}

TEST_CASE("item images are webp and stay within the size limit", "[item]") {
    const manotete::tests::temp_dir temp;
    using file::file_io;
    using file::join;

    SECTION("an oversized image shrinks until it fits") {
        manotete::engine::media::image source;
        source.width = 1024;
        source.height = 1024;

        source.pixels.resize(static_cast<std::size_t>(source.width) *
                             static_cast<std::size_t>(source.height) * 4U);

        std::uint32_t state = 0x12345678U;

        for (std::uint8_t &pixel : source.pixels) {
            state ^= state << 13U;
            state ^= state >> 17U;
            state ^= state << 5U;
            pixel = static_cast<std::uint8_t>(state & 0xFFU);
        }

        const std::string input =
            join({.directory = temp.path(), .name = "input.webp"});

        const std::string output =
            join({.directory = temp.path(), .name = "output.webp"});

        REQUIRE(source.save_webp(input, 100.0F));
        REQUIRE(file_io::size(input).value_or(0U) > item::item_image_limit);
        REQUIRE(item::prepare_image(input, output));
        REQUIRE(file_io::size(output).value_or(0U) > 0U);
        REQUIRE(file_io::size(output).value_or(0U) <= item::item_image_limit);

        const std::vector<std::uint8_t> bytes = file_io::read(output);
        REQUIRE(bytes.size() >= 12U);
        REQUIRE(std::memcmp(bytes.data(), "RIFF", 4) == 0);

        const std::span<const std::uint8_t> byte_view(bytes);

        REQUIRE(std::memcmp(byte_view.subspan(8U, 4U).data(), "WEBP", 4) == 0);

        const manotete::engine::media::image decoded =
            manotete::engine::media::image::load(output).value_or(
                manotete::engine::media::image{});

        REQUIRE(decoded.width > 0);
        REQUIRE(std::max(decoded.width, decoded.height) < 1024);
    }

    SECTION("a small webp is kept and bad input is refused") {
        manotete::engine::media::image small;
        small.width = 8;
        small.height = 8;
        small.pixels.assign(std::size_t{8} * 8U * 4U, 200U);

        const std::string input =
            join({.directory = temp.path(), .name = "small.webp"});

        const std::string output =
            join({.directory = temp.path(), .name = "copy.webp"});

        REQUIRE(small.save_webp(input, 90.0F));
        REQUIRE(item::prepare_image(input, output));
        REQUIRE(file_io::read(input) == file_io::read(output));

        const std::string bad =
            join({.directory = temp.path(), .name = "bad.png"});

        REQUIRE(file_io::write_text(bad, "not an image"));

        REQUIRE_FALSE(item::prepare_image(
            bad, join({.directory = temp.path(), .name = "bad.webp"})));
    }
}
