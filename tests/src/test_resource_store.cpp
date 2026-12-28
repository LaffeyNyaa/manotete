#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/core/sha256.h"
#include "manotete/engine/core/task_pool.h"
#include "manotete/game/data/library_index.h"
#include "manotete/game/net/resource_store.h"
#include "manotete/tests/test_files.h"
#include "manotete/tests/test_temp_dir.h"
#include "manotete/tests/test_wait.h"

namespace {
namespace core = manotete::engine::core;
namespace data = manotete::game::data;
namespace net = manotete::game::net;
namespace tests = manotete::tests;

class resource_store_fixture {
  public:
    static void settle(net::resource_store &store) {
        tests::test_wait::pump_until_idle([&store] { return store.checking(); },
                                          [&store] { store.pump(); },
                                          std::chrono::seconds(30));

        REQUIRE_FALSE(store.checking());
    }

    static bool deliver(net::resource_store &store, int index,
                        const std::string &payload) {
        bool done = false;
        const auto sz = static_cast<std::uint32_t>(payload.size());
        const std::vector<std::uint8_t> bytes(payload.begin(), payload.end());

        return store.receive_chunk(
                   index,
                   {.chunk_index = 0, .chunk_count = 1, .total_size = sz}, 0,
                   std::as_bytes(std::span(bytes)), &done) &&
               done;
    }
};
} // namespace

TEST_CASE("resource accounting, cache trust and index lookups",
          "[resource_store]") {
    const tests::temp_dir temp;
    core::task_pool pool(1);
    net::resource_store store(temp.path(), &pool);
    std::array<std::uint8_t, net::hash_size> thumbnail = {1};
    const std::string thumb = "maps/map_001/thumbnail.webp";

    const std::optional<int> base =
        store.add(std::as_bytes(std::span(thumbnail)), 4096,
                  static_cast<net::resource_kind>(1), 0, thumb);

    REQUIRE(base.has_value());

    const std::optional<int> scene = store.add(
        std::as_bytes(std::span(thumbnail)), 8192,
        static_cast<net::resource_kind>(2), 0, "maps/map_001/scene.webp");

    REQUIRE(scene.has_value());
    REQUIRE_FALSE(store.at(0)->fetchable);

    const std::vector<std::uint8_t> payload(net::chunk_size + 512, 'p');
    const auto digest = core::sha256(payload.data(), payload.size());
    const auto sz = static_cast<std::uint32_t>(payload.size());
    const auto first = static_cast<std::uint32_t>(net::chunk_size);
    const std::span<const std::uint8_t> cells{payload};

    const int idx = store
                        .add(std::as_bytes(std::span(digest)), sz,
                             static_cast<net::resource_kind>(1), 0, "voice.ogg")
                        .value_or(-1);

    bool done = false;

    REQUIRE(store.receive_chunk(idx, {0, 2, sz}, 0,
                                std::as_bytes(cells.first(first)), &done));

    store.reset_download(idx);
    REQUIRE(store.received_bytes() == 0U);

    REQUIRE(store.receive_chunk(idx, {0, 2, sz}, 0,
                                std::as_bytes(cells.first(first)), &done));

    REQUIRE(store.receive_chunk(idx, {1, 2, sz}, first,
                                std::as_bytes(cells.subspan(first)), &done));

    REQUIRE(done);

    const std::string before = R"({"a":1})";
    const std::string after = R"({"a":2})";
    const std::string_view rel = "characters/hiro/character.json";
    const auto old = core::sha256(before.data(), before.size());
    const auto fresh = core::sha256(after.data(), after.size());
    const auto old_len = static_cast<std::uint32_t>(before.size());
    const auto new_len = static_cast<std::uint32_t>(after.size());
    net::resource_store writer(temp.path(), &pool);

    REQUIRE(resource_store_fixture::deliver(
        writer,
        writer
            .add(std::as_bytes(std::span(old)), old_len,
                 static_cast<net::resource_kind>(1), 0, rel)
            .value_or(-1),
        before));

    net::resource_store reloaded(temp.path(), &pool);

    const std::size_t cached = static_cast<std::size_t>(
        reloaded
            .add(std::as_bytes(std::span(old)), old_len,
                 static_cast<net::resource_kind>(1), 0, rel)
            .value_or(-1));

    resource_store_fixture::settle(reloaded);
    REQUIRE(reloaded.at(cached)->available);

    const std::size_t changed = static_cast<std::size_t>(
        reloaded
            .add(std::as_bytes(std::span(fresh)), new_len,
                 static_cast<net::resource_kind>(1), 0, rel)
            .value_or(-1));

    resource_store_fixture::settle(reloaded);
    REQUIRE_FALSE(reloaded.at(changed)->available);

    REQUIRE_FALSE(resource_store_fixture::deliver(
        reloaded, static_cast<int>(changed), before));

    REQUIRE(resource_store_fixture::deliver(reloaded, static_cast<int>(changed),
                                            after));

    REQUIRE(reloaded.cache_file(std::as_bytes(std::span(fresh)),
                                "characters/a/voice.ogg") ==
            reloaded.cache_file(std::as_bytes(std::span(fresh)),
                                "characters/b/voice.ogg"));

    const std::string stored = "stored character";
    const std::string sprite = temp.path() + "/characters/hiro/sprite.png";
    tests::write_file(sprite, stored);
    data::library_index lookup(temp.path());
    lookup.start();

    while (!lookup.ready()) {
        lookup.pump();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    REQUIRE(lookup.find(core::sha256(stored.data(), stored.size())) == sprite);
}
