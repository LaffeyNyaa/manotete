#include "mano/game/net/resource_store.h"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
#include <thread>

#include "mano/engine/core/sha256.h"
#include "mano/engine/core/task.h"
#include "mano/engine/platform/file.h"

#include "mano/game/data/library_index.h"

#include "mano/tests/test_temp_dir.h"

namespace {

using mano::engine::core::sha256;
using mano::engine::core::sha256_digest;
using mano::engine::core::task_pool;
using mano::game::data::library_index;
using mano::game::net::chunk_size;
using mano::game::net::hash_size;
using mano::game::net::resource_store;
using mano::tests::make_temp_dir;
using mano::tests::remove_temp_dir;

void filled_hash(std::uint8_t hash[hash_size], std::uint8_t seed) {
    for (std::size_t index = 0; index < hash_size; ++index) {
        hash[index] = static_cast<std::uint8_t>(seed + index);
    }
}

void digest_of(std::string_view text, std::uint8_t hash[hash_size]) {
    const sha256_digest digest = sha256(text.data(), text.size());
    std::memcpy(hash, digest.data(), hash_size);
}

/** Waits until every cache check the store started has answered, so a test
    sees the verdict a running frame would see. */
void settle(resource_store &store) {
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::seconds(30);

    while (store.checking() && std::chrono::steady_clock::now() < deadline) {
        store.pump();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    store.pump();
    REQUIRE_FALSE(store.checking());
}

/** Whether the cache holds exactly this content, after any check it needed. */
bool cache_hit_waiting(resource_store &store,
                       const std::uint8_t hash[hash_size], std::string_view rel,
                       std::uint32_t size) {
    if (!store.cache_hit(hash, rel, size)) {
        settle(store);
    }

    return store.cache_hit(hash, rel, size);
}

/** Sends one whole resource as a single chunk, as the transfer does. */
bool deliver(resource_store &store, int index, const std::string &payload) {
    bool completed = false;

    const bool accepted = store.receive_chunk(
        index, 0, 1, static_cast<std::uint32_t>(payload.size()), 0,
        reinterpret_cast<const std::uint8_t *>(payload.data()),
        static_cast<std::uint32_t>(payload.size()), &completed);

    return accepted && completed;
}

/** Downloads one resource so that a later session finds it in the cache. */
void cache_resource(resource_store &store, const std::uint8_t hash[hash_size],
                    std::string_view rel, const std::string &payload) {
    const int index =
        store.add(hash, static_cast<std::uint32_t>(payload.size()), 0, 1, rel);

    REQUIRE(index >= 0);
    REQUIRE_FALSE(store.at(static_cast<std::size_t>(index))->available);
    REQUIRE(deliver(store, index, payload));
    REQUIRE(store.at(static_cast<std::size_t>(index))->available);
}

void write_file(const std::string &path, const std::string &payload) {
    const std::size_t slash = path.find_last_of('/');

    if (slash != std::string::npos) {
        static_cast<void>(
            mano::engine::platform::file::make_dir(path.substr(0, slash)));
    }

    REQUIRE(mano::engine::platform::file::write(path, payload.data(),
                                                payload.size()));
}

void wait_ready(library_index &index) {
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::seconds(30);

    while (!index.ready() && std::chrono::steady_clock::now() < deadline) {
        index.pump();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    index.pump();
    REQUIRE(index.ready());
}

sha256_digest digest_object(std::string_view text) {
    return sha256(text.data(), text.size());
}

constexpr std::string_view character_rel = "characters/hiro/character.json";

} // namespace

TEST_CASE("every missing resource holds the room", "[resource_store]") {
    const std::string user_dir = make_temp_dir();
    task_pool pool(1);
    resource_store store(user_dir, &pool);

    std::uint8_t thumbnail[hash_size];
    std::uint8_t scene[hash_size];
    filled_hash(thumbnail, 1);
    filled_hash(scene, 200);

    REQUIRE(store.add(thumbnail, 4096, 0, 1, "maps/map_001/thumbnail.webp") >=
            0);

    REQUIRE(store.add(scene, 8192, 0, 2, "maps/map_001/scene.webp") >= 0);

    REQUIRE(store.missing_count() == 2);
    REQUIRE(store.total_bytes() == 4096u + 8192u);
    REQUIRE(store.available_bytes() == 0u);

    store.set_path(0, "cache/thumbnail");

    REQUIRE(store.missing_count() == 1);
    REQUIRE(store.available_bytes() == 4096u);

    store.set_path(1, "cache/scene");

    REQUIRE(store.missing_count() == 0);
    REQUIRE(store.available_bytes() == 4096u + 8192u);

    remove_temp_dir(user_dir);
}

TEST_CASE("received_bytes counts a partially downloaded resource",
          "[resource_store]") {
    const std::string user_dir = make_temp_dir();
    const std::string payload(chunk_size + 512, 'p');

    std::uint8_t hash[hash_size];
    digest_of(payload, hash);

    task_pool pool(1);
    resource_store store(user_dir, &pool);

    const auto size = static_cast<std::uint32_t>(payload.size());

    const auto chunks = static_cast<std::uint32_t>(
        (payload.size() + chunk_size - 1) / chunk_size);

    const int index = store.add(hash, size, 0, 1, character_rel);
    REQUIRE(index >= 0);

    const auto *bytes = reinterpret_cast<const std::uint8_t *>(payload.data());
    const auto first = static_cast<std::uint32_t>(chunk_size);

    bool completed = false;

    REQUIRE(store.receive_chunk(index, 0, chunks, size, 0, bytes, first,
                                &completed));

    REQUIRE_FALSE(completed);
    REQUIRE(store.available_bytes() == 0u);
    REQUIRE(store.received_bytes() == first);

    REQUIRE(store.receive_chunk(index, 1, chunks, size, first, bytes + first,
                                size - first, &completed));

    REQUIRE(completed);
    REQUIRE(store.available_bytes() == size);
    REQUIRE(store.received_bytes() == size);

    remove_temp_dir(user_dir);
}

TEST_CASE("an unchanged resource is served from the cache",
          "[resource_store]") {
    const std::string user_dir = make_temp_dir();
    const std::string payload = R"({"id":"hiro","name":"Hiro"})";

    std::uint8_t hash[hash_size];
    digest_of(payload, hash);

    task_pool pool(1);

    {
        resource_store first(user_dir, &pool);
        cache_resource(first, hash, character_rel, payload);
    }

    resource_store second(user_dir, &pool);

    const int index = second.add(
        hash, static_cast<std::uint32_t>(payload.size()), 0, 1, character_rel);

    REQUIRE(index >= 0);
    REQUIRE_FALSE(second.at(static_cast<std::size_t>(index))->available);

    settle(second);

    const mano::game::net::resource_entry *entry =
        second.at(static_cast<std::size_t>(index));

    REQUIRE(entry->available);
    REQUIRE(entry->path == second.cache_file(hash, character_rel));
    REQUIRE(second.missing_count() == 0);

    remove_temp_dir(user_dir);
}

TEST_CASE("a resource whose contents changed is downloaded again",
          "[resource_store]") {
    const std::string user_dir = make_temp_dir();
    const std::string before = R"({"id":"hiro","name":"Hiro"})";
    const std::string after = R"({"id":"hiro","name":"Hiroshi"})";

    std::uint8_t old_hash[hash_size];
    std::uint8_t new_hash[hash_size];
    digest_of(before, old_hash);
    digest_of(after, new_hash);

    task_pool pool(1);
    resource_store store(user_dir, &pool);
    cache_resource(store, old_hash, character_rel, before);

    const int index =
        store.add(new_hash, static_cast<std::uint32_t>(after.size()), 0, 1,
                  character_rel);

    REQUIRE(index >= 0);

    settle(store);

    const mano::game::net::resource_entry *entry =
        store.at(static_cast<std::size_t>(index));

    REQUIRE_FALSE(entry->available);
    REQUIRE(entry->path.empty());
    REQUIRE(entry->size == after.size());
    REQUIRE(store.missing_count() == 1);

    store.refresh();

    REQUIRE_FALSE(store.at(static_cast<std::size_t>(index))->available);

    REQUIRE(deliver(store, index, after));
    REQUIRE(store.at(static_cast<std::size_t>(index))->available);

    remove_temp_dir(user_dir);
}

TEST_CASE("a fresh session does not trust the old copy of a changed resource",
          "[resource_store]") {
    const std::string user_dir = make_temp_dir();
    const std::string before = R"({"id":"hiro","name":"Hiro"})";

    const std::string after =
        R"({"id":"hiro","name":"Hiroshi","color":[1,2,3]})";

    std::uint8_t old_hash[hash_size];
    std::uint8_t new_hash[hash_size];
    digest_of(before, old_hash);
    digest_of(after, new_hash);

    task_pool pool(1);

    {
        resource_store first(user_dir, &pool);
        cache_resource(first, old_hash, character_rel, before);
    }

    resource_store second(user_dir, &pool);

    const int cached =
        second.add(old_hash, static_cast<std::uint32_t>(before.size()), 0, 1,
                   character_rel);

    REQUIRE(cached >= 0);

    settle(second);

    REQUIRE(second.at(static_cast<std::size_t>(cached))->available);

    const int index =
        second.add(new_hash, static_cast<std::uint32_t>(after.size()), 0, 1,
                   character_rel);

    REQUIRE(index == cached);
    REQUIRE_FALSE(second.at(static_cast<std::size_t>(index))->available);
    REQUIRE(second.missing_count() == 1);

    remove_temp_dir(user_dir);
}

TEST_CASE("a resource whose bytes do not match its digest is never cached",
          "[resource_store]") {
    const std::string user_dir = make_temp_dir();
    const std::string truth = R"({"id":"hiro","name":"Hiro"})";
    const std::string impostor = R"({"id":"hiro","name":"Nope"})";

    std::uint8_t hash[hash_size];
    digest_of(truth, hash);

    task_pool pool(1);
    resource_store store(user_dir, &pool);

    const int index = store.add(hash, static_cast<std::uint32_t>(truth.size()),
                                0, 1, character_rel);

    REQUIRE(index >= 0);
    REQUIRE_FALSE(deliver(store, index, impostor));
    REQUIRE_FALSE(store.at(static_cast<std::size_t>(index))->available);
    REQUIRE(store.missing_count() == 1);

    resource_store reloaded(user_dir, &pool);

    REQUIRE_FALSE(cache_hit_waiting(reloaded, hash, character_rel,
                                    static_cast<std::uint32_t>(truth.size())));

    remove_temp_dir(user_dir);
}

TEST_CASE("a damaged cache file is a miss", "[resource_store]") {
    const std::string user_dir = make_temp_dir();
    const std::string payload = R"({"id":"hiro","name":"Hiro"})";

    std::uint8_t hash[hash_size];
    digest_of(payload, hash);

    task_pool pool(1);

    SECTION("a file cut short by a failed write") {
        resource_store writer(user_dir, &pool);
        const std::string path = writer.cache_file(hash, character_rel);
        const std::string half = payload.substr(0, payload.size() / 2);
        write_file(path, half);

        resource_store store(user_dir, &pool);

        const int index =
            store.add(hash, static_cast<std::uint32_t>(payload.size()), 0, 1,
                      character_rel);

        REQUIRE(index >= 0);
        REQUIRE_FALSE(store.at(static_cast<std::size_t>(index))->available);
        REQUIRE(store.missing_count() == 1);

        REQUIRE(deliver(store, index, payload));
        REQUIRE(store.at(static_cast<std::size_t>(index))->available);
    }

    SECTION("a same-sized file whose bytes changed") {
        std::string damaged = payload;
        damaged.back() = 'X';

        REQUIRE(damaged.size() == payload.size());

        resource_store writer(user_dir, &pool);
        write_file(writer.cache_file(hash, character_rel), damaged);

        resource_store store(user_dir, &pool);

        const int index =
            store.add(hash, static_cast<std::uint32_t>(payload.size()), 0, 1,
                      character_rel);

        REQUIRE(index >= 0);
        REQUIRE_FALSE(store.at(static_cast<std::size_t>(index))->available);

        settle(store);

        REQUIRE_FALSE(store.at(static_cast<std::size_t>(index))->available);
        REQUIRE(store.missing_count() == 1);

        REQUIRE(deliver(store, index, payload));
        REQUIRE(store.at(static_cast<std::size_t>(index))->available);
    }

    remove_temp_dir(user_dir);
}

TEST_CASE("identical content under two names shares one cache file",
          "[resource_store]") {
    const std::string user_dir = make_temp_dir();
    const std::string payload = std::string(512, 'v');

    std::uint8_t hash[hash_size];
    digest_of(payload, hash);

    task_pool pool(1);
    resource_store store(user_dir, &pool);

    constexpr std::string_view first_rel = "characters/a/voice.mp3";
    constexpr std::string_view second_rel = "characters/b/voice.mp3";

    cache_resource(store, hash, first_rel, payload);

    const std::string shared_path = store.cache_file(hash, first_rel);

    REQUIRE(shared_path == store.cache_file(hash, second_rel));

    const int index = store.add(
        hash, static_cast<std::uint32_t>(payload.size()), 7, 4, second_rel);

    REQUIRE(index >= 0);

    settle(store);

    const mano::game::net::resource_entry *entry =
        store.at(static_cast<std::size_t>(index));

    REQUIRE(entry->available);
    REQUIRE(entry->path == shared_path);
    REQUIRE(store.missing_count() == 0);

    remove_temp_dir(user_dir);
}

TEST_CASE("the library index finds a manual import by digest",
          "[resource_store]") {
    const std::string user_dir = make_temp_dir();
    const std::string payload = R"({"id":"hiro","name":"Hiro"})";

    const std::string path = mano::engine::platform::file::join(
        mano::engine::platform::file::join(user_dir, "characters"),
        "hiro/character.json");

    write_file(path, payload);

    library_index index(user_dir);
    index.start();
    wait_ready(index);

    REQUIRE(index.find(digest_object(payload)) == path);
    REQUIRE(index.find(digest_object("nobody wrote this")).empty());

    remove_temp_dir(user_dir);
}

TEST_CASE("the library index keeps the first file with the same content",
          "[resource_store]") {
    const std::string user_dir = make_temp_dir();
    const std::string payload = std::string(64, 'i');

    const std::string character_path = mano::engine::platform::file::join(
        mano::engine::platform::file::join(user_dir, "characters"),
        "hiro/sprite.png");

    const std::string map_path = mano::engine::platform::file::join(
        mano::engine::platform::file::join(user_dir, "maps"),
        "map_001/sprite.png");

    write_file(character_path, payload);
    write_file(map_path, payload);

    library_index index(user_dir);
    index.start();
    wait_ready(index);

    REQUIRE(index.find(digest_object(payload)) == character_path);

    remove_temp_dir(user_dir);
}

TEST_CASE("a restarted download starts over", "[resource_store]") {
    const std::string user_dir = make_temp_dir();
    const std::string payload(chunk_size + 512, 'r');

    std::uint8_t hash[hash_size];
    digest_of(payload, hash);

    task_pool pool(1);
    resource_store store(user_dir, &pool);

    const auto size = static_cast<std::uint32_t>(payload.size());

    const auto chunks = static_cast<std::uint32_t>(
        (payload.size() + chunk_size - 1) / chunk_size);

    const int index = store.add(hash, size, 0, 1, character_rel);
    REQUIRE(index >= 0);

    const auto *bytes = reinterpret_cast<const std::uint8_t *>(payload.data());
    const auto first = static_cast<std::uint32_t>(chunk_size);

    bool completed = false;

    REQUIRE(store.receive_chunk(index, 0, chunks, size, 0, bytes, first,
                                &completed));

    REQUIRE(store.downloading(index));
    REQUIRE(store.received_bytes() == first);

    store.reset_download(index);

    REQUIRE_FALSE(store.downloading(index));
    REQUIRE(store.received_bytes() == 0u);

    REQUIRE(store.receive_chunk(index, 0, chunks, size, 0, bytes, first,
                                &completed));

    REQUIRE(store.receive_chunk(index, 1, chunks, size, first, bytes + first,
                                size - first, &completed));

    REQUIRE(completed);
    REQUIRE(store.at(static_cast<std::size_t>(index))->available);

    remove_temp_dir(user_dir);
}

TEST_CASE("a cache check in flight is reported for its own resource",
          "[resource_store]") {
    const std::string user_dir = make_temp_dir();
    const std::string payload = R"({"id":"hiro","name":"Hiro"})";

    std::uint8_t hash[hash_size];
    digest_of(payload, hash);

    task_pool pool(1);

    {
        resource_store first(user_dir, &pool);
        cache_resource(first, hash, character_rel, payload);
    }

    resource_store second(user_dir, &pool);

    const int index = second.add(
        hash, static_cast<std::uint32_t>(payload.size()), 0, 1, character_rel);

    REQUIRE(index >= 0);

    REQUIRE(second.cache_check_pending(hash, character_rel));
    REQUIRE_FALSE(second.cache_check_pending(hash, "characters/other/sprite"));

    settle(second);

    REQUIRE_FALSE(second.cache_check_pending(hash, character_rel));

    REQUIRE(second.cache_hit(hash, character_rel,
                             static_cast<std::uint32_t>(payload.size())));

    remove_temp_dir(user_dir);
}

TEST_CASE("fetchable follows the announced catalog content",
          "[resource_store]") {
    const std::string user_dir = make_temp_dir();

    const std::string before = R"({"id":"hiro","name":"Hiro"})";
    const std::string after = R"({"id":"hiro","name":"Hiroshi"})";

    std::uint8_t old_hash[hash_size];
    std::uint8_t new_hash[hash_size];
    digest_of(before, old_hash);
    digest_of(after, new_hash);

    task_pool pool(1);
    resource_store store(user_dir, &pool);

    const auto old_size = static_cast<std::uint32_t>(before.size());
    const auto new_size = static_cast<std::uint32_t>(after.size());

    const int index = store.add(old_hash, old_size, 0, 1, character_rel);
    REQUIRE(index >= 0);

    store.at(static_cast<std::size_t>(index))->fetchable = true;

    const int repeated = store.add(old_hash, old_size, 0, 1, character_rel);

    REQUIRE(repeated == index);
    REQUIRE(store.at(static_cast<std::size_t>(index))->fetchable);

    const int changed = store.add(new_hash, new_size, 0, 1, character_rel);

    REQUIRE(changed == index);
    REQUIRE_FALSE(store.at(static_cast<std::size_t>(index))->fetchable);

    remove_temp_dir(user_dir);
}
