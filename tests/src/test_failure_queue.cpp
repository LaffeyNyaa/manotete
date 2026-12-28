#include <optional>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/platform/failure_queue.h"

namespace {
namespace file = manotete::engine::platform::file;

using file::file_failure;
using file::file_operation;

class failure_queue_fixture {
  public:
    static void drain() {
        while (file::failure_queue::instance().take().has_value()) {
        }
    }
};
} // namespace

TEST_CASE("the failure queue holds the newest failures for the dialog",
          "[platform][failure]") {
    SECTION("the oldest failure is the next one the frame takes") {
        failure_queue_fixture::drain();
        auto &queue = file::failure_queue::instance();

        REQUIRE_FALSE(queue.take().has_value());

        queue.report(file_operation::Write, "first.txt", "disk gone");
        queue.report(file_operation::Remove, "second.txt", "in use");

        const std::optional<file_failure> first = queue.take();

        REQUIRE(first.has_value());

        // A real branch is what the tidy guard analysis understands; a Catch
        // assertion macro alone never proves the optional filled.
        if (first) {
            REQUIRE(first->operation == file_operation::Write);
            REQUIRE(first->path == "first.txt");
            REQUIRE(first->detail == "disk gone");
        }

        const std::optional<file_failure> second = queue.take();

        REQUIRE(second.has_value());

        if (second) {
            REQUIRE(second->path == "second.txt");
        }

        REQUIRE_FALSE(queue.take().has_value());
    }

    SECTION("only the newest eight wait while a writer keeps failing") {
        failure_queue_fixture::drain();
        auto &queue = file::failure_queue::instance();

        REQUIRE_FALSE(queue.take().has_value());

        for (int round = 0; round < 12; ++round) {
            queue.report(file_operation::Copy, "path" + std::to_string(round),
                         "detail");
        }

        const std::optional<file_failure> oldest = queue.take();

        REQUIRE(oldest.has_value());

        if (oldest) {
            REQUIRE(oldest->path == "path4");
        }

        // The queue is positional: the second entry has to be taken even though
        // the assertion only reads its operation, or the sweep below shifts.
        const std::optional<file_failure> copied = queue.take();

        REQUIRE(copied.has_value());

        if (copied) {
            REQUIRE(copied->operation == file_operation::Copy);
        }

        for (int taken = 6; taken < 12; ++taken) {
            const std::optional<file_failure> row = queue.take();

            REQUIRE(row.has_value());

            if (row) {
                REQUIRE(row->path == "path" + std::to_string(taken));
            }
        }

        REQUIRE_FALSE(queue.take().has_value());
    }

    SECTION("a writer outside the file helpers joins the same queue") {
        failure_queue_fixture::drain();

        REQUIRE_FALSE(file::failure_queue::take_failure().has_value());

        file::failure_queue::record_failure(file_operation::MakeDir, "folder",
                                            "denied");

        const std::optional<file_failure> through_instance =
            file::failure_queue::instance().take();

        REQUIRE(through_instance.has_value());

        if (through_instance) {
            REQUIRE(through_instance->operation == file_operation::MakeDir);
        }

        file::failure_queue::record_failure(file_operation::Write, "other",
                                            "denied");

        const std::optional<file_failure> through_function =
            file::failure_queue::take_failure();

        REQUIRE(through_function.has_value());

        if (through_function) {
            REQUIRE(through_function->path == "other");
        }

        REQUIRE_FALSE(file::failure_queue::take_failure().has_value());
    }
}
