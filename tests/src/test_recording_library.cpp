#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string>
#include <thread>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/core/task_pool.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/recording/event.h"
#include "manotete/game/recording/journal.h"
#include "manotete/game/recording/library.h"
#include "manotete/game/recording/paths.h"
#include "manotete/game/recording/recorder.h"
#include "manotete/game/ui/recording_manager_shared.h"
#include "manotete/tests/test_i18n.h"
#include "manotete/tests/test_recording.h"
#include "manotete/tests/test_temp_dir.h"

namespace {
namespace recording = manotete::game::recording;
namespace file = manotete::engine::platform::file;
namespace keys = manotete::engine::i18n::key;
using manotete::tests::localized;
using manotete::tests::sample_manifest;
using manotete::tests::temp_dir;

/// Where a fixture recording sits on the timeline. Bundled so a start can never
/// land in the duration's slot.
struct span_ms {
    std::int64_t start_ms = 0;
    std::uint64_t duration_ms = 0;
};

std::string mk(const std::string &root, const std::string &name,
               const span_ms &span, bool finalized = true, int format = 0) {
    const std::string dir = file::join({.directory = root, .name = name});
    recording::manifest info = sample_manifest();
    recording::event chat;
    std::string error;

    info.name = name;
    info.start_ms = span.start_ms;
    info.duration_ms = span.duration_ms;
    info.format_version = format == 0 ? recording::format_version : format;
    chat.kind = recording::event_kind::Chat;
    chat.time_ms = static_cast<std::int64_t>(span.duration_ms);
    chat.chat.text = "hello";
    REQUIRE(file::make_dir(dir));

    REQUIRE(recording::append_events(file::join({dir, recording::events_name}),
                                     {recording::encode_event(chat)}));

    if (finalized) {
        REQUIRE(recording::write_manifest(dir, info, error));
        REQUIRE(file::write_text(file::join({dir, recording::done_name}), ""));
    }

    return dir;
}

recording::library_result settle(recording::library &library) {
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::seconds(60);

    while (library.busy() && std::chrono::steady_clock::now() < deadline) {
        library.update();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    library.update();
    REQUIRE_FALSE(library.busy());
    return library.take_result();
}

/// Where a second window's activity lock for `directory` would sit, so that a
/// fixture can hold a recording without a second process.
std::string lock_file(const std::string &directory) {
    return file::join({
        .directory = directory,
        .name = std::string(recording::lock_file_prefix) + "beat",
    });
}
} // namespace

TEST_CASE("recording library lists, prunes and edits", "[recording]") {
    const temp_dir base;
    const std::string root = recording::recordings_root(base.path());
    manotete::engine::core::task_pool pool(1);

    REQUIRE(file::make_dir(root));
    recording::library library(root, pool);

    SECTION("a scan repairs, flags a newer format and edits the disk") {
        const std::string alpha =
            mk(root, "alpha", {.start_ms = 1000, .duration_ms = 100});

        mk(root, "late", {.start_ms = 6000, .duration_ms = 7000}, false);

        mk(root, "future", {.start_ms = 9000, .duration_ms = 500}, true,
           recording::format_version + 1);

        library.refresh();
        settle(library);
        REQUIRE(library.entries().size() == 3);
        REQUIRE(library.entries().at(0).name == "alpha");
        REQUIRE_FALSE(library.entries().at(1).playable);

        REQUIRE(library.entries().at(1).error ==
                localized(keys::recordingErrorVersion));

        REQUIRE(library.entries().at(2).meta.duration_ms == 7000);
        library.rename(0, "  ");
        REQUIRE(settle(library).message == localized(keys::errNameEmpty));
        library.rename(0, "gamma");
        REQUIRE(settle(library).ok);
        REQUIRE_FALSE(file::is_directory(alpha));
        library.remove(0);
        REQUIRE(settle(library).ok);
        REQUIRE(library.entries().size() == 2);
    }

    SECTION("pruning keeps the newest and cuts a short recording") {
        std::vector<std::string> many;
        many.reserve(recording::max_recordings + 2);

        for (std::size_t index = 0; index < recording::max_recordings + 2;
             ++index) {
            many.push_back(
                mk(root, std::to_string(index),
                   {
                       .start_ms = static_cast<std::int64_t>(index) * 1000,
                       .duration_ms = 100,
                   }));
        }

        recording::prune_recordings(root, many.back());
        REQUIRE_FALSE(file::is_directory(many.at(1)));
        library.prune_short({many.back()});
        settle(library);
        REQUIRE_FALSE(file::is_directory(many.at(3)));
        REQUIRE(file::is_directory(many.back()));
    }

    SECTION("a recording another window holds is left alone") {
        const std::string held =
            mk(root, "held", {.start_ms = 7000, .duration_ms = 5000});

        const std::string writing =
            mk(root, "writing", {.start_ms = 8000, .duration_ms = 5000}, false);

        const std::string held_lock = lock_file(held);
        const std::string writing_lock = lock_file(writing);

        REQUIRE(file::write_text(held_lock, "manotete\n"));
        REQUIRE(file::write_text(writing_lock, "manotete\n"));

        library.refresh();
        settle(library);
        REQUIRE(library.entries().size() == 2);

        // The repair pass that normally turns a journal into a finished
        // recording stays away from a directory someone is writing.
        REQUIRE(library.entries().at(1).name == "writing");
        REQUIRE(library.entries().at(1).meta.duration_ms == 0);

        library.prune_short({});
        settle(library);
        REQUIRE(file::is_directory(held));

        REQUIRE(file::remove_quiet(held_lock));
        library.prune_short({});
        settle(library);
        REQUIRE_FALSE(file::is_directory(held));
        REQUIRE(file::is_directory(recording::trash_directory(root)));

        library.refresh();
        settle(library);
        REQUIRE(library.entries().size() == 1);
        REQUIRE(library.entries().at(0).name == "writing");
    }
}

TEST_CASE("wall clock stamps stay exact across their memo", "[recording]") {
    const std::int64_t stamp_ms = 1700000000123;

    const std::string first = manotete::game::ui::wall_clock(stamp_ms);

    REQUIRE(first == manotete::game::ui::wall_clock(stamp_ms));
    REQUIRE(first.size() == 16);
    REQUIRE(first.at(4) == '-');
    REQUIRE(first.at(7) == '-');
    REQUIRE(first.at(10) == ' ');
    REQUIRE(first.at(13) == ':');

    // The memo clears itself when the budget runs out; the rows repeat their
    // handful of stamps every frame, so a cleared memo must answer identically
    // instead of drifting.
    SECTION("a stream beyond the memo budget still answers exactly") {
        std::string earliest;

        for (int minute = 0; minute < 1200; ++minute) {
            earliest = manotete::game::ui::wall_clock(
                stamp_ms - (static_cast<std::int64_t>(minute) * 60000LL));
        }

        REQUIRE(manotete::game::ui::wall_clock(stamp_ms) == first);

        REQUIRE(manotete::game::ui::wall_clock(stamp_ms - (1199LL * 60000LL)) ==
                earliest);
    }
}
