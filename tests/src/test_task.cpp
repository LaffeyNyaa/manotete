#include <atomic>
#include <chrono>
#include <cstddef>
#include <thread>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/core/task_pool.h"

namespace {
using manotete::engine::core::task_pool;

constexpr std::chrono::seconds wait_budget{10};

void wait_for_executed(const std::atomic<int> &executed, int expected) {
    const auto deadline = std::chrono::steady_clock::now() + wait_budget;

    while (executed.load() < expected &&
           std::chrono::steady_clock::now() < deadline) {
        std::this_thread::yield();
    }

    REQUIRE(executed.load() >= expected);
}

void check_submit_and_poll(int worker_count) {
    const int job_count = 16;
    std::atomic<int> executed{0};

    task_pool pool(worker_count);

    REQUIRE_FALSE(pool.submit({.work = task_pool::job{}, .discard = {}}));

    for (int index = 0; index < job_count; ++index) {
        REQUIRE(pool.submit(
            {.work = [&executed] { executed.fetch_add(1); }, .discard = {}}));
    }

    REQUIRE(pool.pending() == static_cast<std::size_t>(job_count));

    wait_for_executed(executed, job_count);

    int polled = 0;
    const auto deadline = std::chrono::steady_clock::now() + wait_budget;

    while (polled < job_count && std::chrono::steady_clock::now() < deadline) {
        if (pool.poll()) {
            ++polled;
        } else {
            std::this_thread::yield();
        }
    }

    REQUIRE(polled == job_count);
    REQUIRE(pool.pending() == 0);
    REQUIRE_FALSE(pool.poll());
}

void check_discard_on_destroy(int worker_count) {
    const int job_count = 16;
    std::atomic<int> executed{0};
    std::atomic<int> discarded{0};

    {
        task_pool pool(worker_count);

        for (int index = 0; index < job_count; ++index) {
            REQUIRE(pool.submit(
                {.work = [&executed] { executed.fetch_add(1); },
                 .discard = [&discarded] { discarded.fetch_add(1); }}));
        }

        wait_for_executed(executed, job_count);
    }

    REQUIRE(discarded.load() == job_count);
}
} // namespace

TEST_CASE("task_pool runs submitted jobs and discards uncollected ones",
          "[task]") {
    SECTION("one worker") {
        check_submit_and_poll(1);
        check_discard_on_destroy(1);
    }

    SECTION("four workers") {
        check_submit_and_poll(4);
        check_discard_on_destroy(4);
    }
}
