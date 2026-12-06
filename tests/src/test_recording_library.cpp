#include "mano/game/recording/library.h"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

#include "mano/engine/core/task.h"
#include "mano/engine/i18n/locale.h"
#include "mano/engine/platform/file.h"
#include "mano/game/net/protocol.h"
#include "mano/game/recording/event.h"
#include "mano/game/recording/journal.h"
#include "mano/game/recording/manifest.h"
#include "mano/game/recording/package.h"
#include "mano/game/recording/paths.h"
#include "mano/game/recording/recorder.h"

#include "mano/tests/test_temp_dir.h"

namespace {

namespace recording = mano::game::recording;
namespace keys = mano::engine::i18n::key;
namespace file = mano::engine::platform::file;
namespace fs = std::filesystem;

using recording::event;
using recording::event_kind;
using recording::manifest;
using recording::recording_info;

constexpr auto wait_timeout = std::chrono::seconds(30);

struct temp_root {
    std::string base;
    std::string root;

    temp_root() {
        base = mano::tests::make_temp_dir();
        root = recording::recordings_root(base);

        std::error_code error;
        fs::create_directories(file::native_path(root), error);
        REQUIRE_FALSE(error);
    }

    ~temp_root() { mano::tests::remove_temp_dir(base); }

    temp_root(const temp_root &) = delete;
    temp_root &operator=(const temp_root &) = delete;
};

struct recording_seed {
    std::string name;
    std::int64_t start_ms = 0;
    std::uint64_t duration_ms = 0;
    int format = recording::format_version;
    bool write_manifest = true;
    bool finalize = true;
};

recording_seed seed_of(const std::string &name, std::int64_t start_ms,
                       std::uint64_t duration_ms) {
    recording_seed seed;
    seed.name = name;
    seed.start_ms = start_ms;
    seed.duration_ms = duration_ms;
    return seed;
}

bool directory_exists(const std::string &path) {
    std::error_code error;
    const bool exists = fs::is_directory(file::native_path(path), error);
    return exists && !error;
}

std::size_t count_subdirectories(const std::string &root) {
    std::size_t count = 0;
    std::error_code error;

    fs::directory_iterator iterator(file::native_path(root), error);
    const fs::directory_iterator finish;

    while (!error && iterator != finish) {
        std::error_code entry_error;

        if (iterator->is_directory(entry_error)) {
            ++count;
        }

        iterator.increment(error);
    }

    return count;
}

void append_journal_event(const std::string &directory, std::uint64_t time_ms) {
    event chat;
    chat.time_ms = time_ms;
    chat.kind = event_kind::Chat;
    chat.chat.speaker = 2;
    chat.chat.scene = 0;
    chat.chat.text = "later";

    std::vector<std::string> lines;
    lines.push_back(recording::encode_event(chat));

    REQUIRE(recording::append_events(
        file::join(directory, recording::events_name), lines));
}

void write_journal(const std::string &directory, std::uint64_t last_ms) {
    event chat;
    chat.time_ms = 0;
    chat.kind = event_kind::Chat;
    chat.chat.speaker = 1;
    chat.chat.scene = 0;
    chat.chat.text = "hello";

    std::vector<std::string> lines;
    lines.push_back(recording::encode_event(chat));

    if (last_ms > 0) {
        chat.time_ms = last_ms;
        chat.chat.text = "goodbye";
        lines.push_back(recording::encode_event(chat));
    }

    REQUIRE(recording::append_events(
        file::join(directory, recording::events_name), lines));
}

std::string make_recording(const std::string &root,
                           const recording_seed &seed) {
    const std::string directory = file::join(root, seed.name);
    REQUIRE(file::make_dir(directory));

    if (seed.write_manifest) {
        manifest meta;
        meta.format_version = seed.format;

        meta.protocol_version =
            static_cast<int>(mano::game::net::protocol_version);

        meta.name = seed.name;
        meta.room_name = "Test Room";
        meta.map_name = "Test Map";
        meta.start_ms = seed.start_ms;

        meta.end_ms =
            seed.start_ms + static_cast<std::int64_t>(seed.duration_ms);

        meta.duration_ms = seed.duration_ms;

        std::string error;
        REQUIRE(recording::write_manifest(directory, meta, error));
    }

    write_journal(directory, seed.duration_ms);

    if (seed.finalize) {
        REQUIRE(
            file::write_text(file::join(directory, recording::done_name), ""));
    }

    REQUIRE(file::make_dir(file::join(directory, recording::assets_name)));
    return directory;
}

bool add_large_asset(const std::string &directory, std::uint64_t bytes) {
    const std::string assets = file::join(directory, recording::assets_name);

    if (!file::make_dir(assets)) {
        return false;
    }

    const std::string path = file::join(assets, "large.bin");

    std::ofstream stream(file::native_path(path),
                         std::ios::binary | std::ios::trunc);

    if (!stream.is_open()) {
        return false;
    }

    stream.seekp(static_cast<std::streamoff>(bytes - 1));
    stream.put('\0');
    const bool written = stream.good();
    stream.close();

    if (!written) {
        file::remove(path);
        return false;
    }

    return file::exists(path);
}

bool has_capacity(const std::string &root, std::uint64_t bytes) {
    std::error_code error;
    const fs::space_info space = fs::space(file::native_path(root), error);
    return !error && space.available >= bytes;
}

void wait_idle(recording::library &library) {
    const auto deadline = std::chrono::steady_clock::now() + wait_timeout;

    while (library.busy()) {
        if (std::chrono::steady_clock::now() >= deadline) {
            FAIL("recording library job timed out");
        }

        library.update();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    library.update();
}

void rescan(recording::library &library) {
    library.refresh();
    wait_idle(library);
}

recording::library_result finish(recording::library &library) {
    wait_idle(library);
    return library.take_result();
}

std::size_t index_of(const std::vector<recording_info> &entries,
                     const std::string &name) {
    for (std::size_t index = 0; index < entries.size(); ++index) {
        if (entries[index].name == name) {
            return index;
        }
    }

    return entries.size();
}

} // namespace

TEST_CASE("recording library lists playable recordings", "[recording]") {
    temp_root env;
    mano::engine::core::task_pool pool(1);

    make_recording(env.root, seed_of("newer", 2000, 500));

    make_recording(env.root, seed_of("older", 1000, 300));

    const std::string stray = file::join(env.root, "stray");
    REQUIRE(file::make_dir(stray));
    REQUIRE(file::write_text(file::join(stray, "note.txt"), "not a recording"));

    recording::library library(env.root, pool);

    library.refresh();
    REQUIRE(library.busy());
    REQUIRE(library.scanning());
    wait_idle(library);
    REQUIRE_FALSE(library.busy());
    REQUIRE_FALSE(library.scanning());

    REQUIRE(library.entries().size() == 2);
    REQUIRE(library.entries()[0].name == "newer");
    REQUIRE(library.entries()[1].name == "older");

    for (const recording_info &entry : library.entries()) {
        REQUIRE(entry.playable);
        REQUIRE(entry.error.empty());
    }

    REQUIRE(library.consume_changed());
    REQUIRE_FALSE(library.consume_changed());

    rescan(library);
    REQUIRE_FALSE(library.consume_changed());
}

TEST_CASE("recording library recovers interrupted recordings on scan",
          "[recording]") {
    temp_root env;
    mano::engine::core::task_pool pool(1);

    const std::string finished =
        make_recording(env.root, seed_of("finished", 1000, 100));

    recording_seed interrupted_seed = seed_of("interrupted", 5000, 0);
    interrupted_seed.finalize = false;
    const std::string interrupted = make_recording(env.root, interrupted_seed);
    append_journal_event(interrupted, 4000);

    recording_seed missing_seed = seed_of("missing-manifest", 0, 0);
    missing_seed.write_manifest = false;
    missing_seed.finalize = false;
    const std::string missing = make_recording(env.root, missing_seed);
    append_journal_event(missing, 3000);

    recording_seed damaged_seed = seed_of("damaged-manifest", 0, 0);
    damaged_seed.write_manifest = false;
    damaged_seed.finalize = false;
    const std::string damaged = make_recording(env.root, damaged_seed);
    append_journal_event(damaged, 2500);

    REQUIRE(file::write_text(file::join(damaged, recording::manifest_name),
                             "not json"));

    recording::library library(env.root, pool);
    rescan(library);

    REQUIRE(library.entries().size() == 4);
    REQUIRE(library.consume_changed());

    const std::size_t finished_index = index_of(library.entries(), "finished");
    REQUIRE(finished_index < library.entries().size());
    REQUIRE_FALSE(library.entries()[finished_index].meta.recovered);

    const std::size_t interrupted_index =
        index_of(library.entries(), "interrupted");

    REQUIRE(interrupted_index < library.entries().size());

    const recording_info &interrupted_entry =
        library.entries()[interrupted_index];

    REQUIRE(interrupted_entry.playable);
    REQUIRE(interrupted_entry.meta.recovered);
    REQUIRE(interrupted_entry.meta.duration_ms == 4000);
    REQUIRE(interrupted_entry.meta.end_ms == 9000);
    REQUIRE(file::exists(file::join(interrupted, recording::done_name)));

    const std::size_t missing_index =
        index_of(library.entries(), "missing-manifest");

    REQUIRE(missing_index < library.entries().size());

    const recording_info &missing_entry = library.entries()[missing_index];
    REQUIRE(missing_entry.playable);
    REQUIRE(missing_entry.meta.recovered);
    REQUIRE(missing_entry.meta.start_ms == 0);
    REQUIRE(missing_entry.meta.duration_ms == 3000);
    REQUIRE(missing_entry.meta.end_ms == 3000);
    REQUIRE(missing_entry.meta.room_name.empty());
    REQUIRE(missing_entry.meta.map_name.empty());
    REQUIRE(file::exists(file::join(missing, recording::done_name)));

    const std::size_t damaged_index =
        index_of(library.entries(), "damaged-manifest");

    REQUIRE(damaged_index < library.entries().size());

    const recording_info &damaged_entry = library.entries()[damaged_index];
    REQUIRE(damaged_entry.playable);
    REQUIRE(damaged_entry.meta.recovered);
    REQUIRE(damaged_entry.meta.duration_ms == 2500);
    REQUIRE(damaged_entry.meta.start_ms == 0);
    REQUIRE(file::exists(file::join(damaged, recording::done_name)));

    manifest repaired;
    std::string error;
    REQUIRE(recording::read_manifest(damaged, repaired, error));
    REQUIRE(repaired.name == "damaged-manifest");
    REQUIRE(repaired.recovered);
    REQUIRE(repaired.format_version == recording::format_version);
}

TEST_CASE("recording library marks incompatible manifests unplayable",
          "[recording]") {
    temp_root env;
    mano::engine::core::task_pool pool(1);

    recording_seed future_seed = seed_of("future", 2000, 500);
    future_seed.format = recording::format_version + 1;
    const std::string future = make_recording(env.root, future_seed);
    make_recording(env.root, seed_of("current", 1000, 500));

    recording::library library(env.root, pool);
    rescan(library);

    REQUIRE(library.entries().size() == 2);

    const std::size_t future_index = index_of(library.entries(), "future");
    REQUIRE(future_index < library.entries().size());
    REQUIRE_FALSE(library.entries()[future_index].playable);

    REQUIRE(library.entries()[future_index].error ==
            std::string(mano::engine::i18n::tr(keys::recordingErrorVersion)));

    REQUIRE(directory_exists(future));

    const std::size_t current_index = index_of(library.entries(), "current");
    REQUIRE(current_index < library.entries().size());
    REQUIRE(library.entries()[current_index].playable);
    REQUIRE(library.entries()[current_index].error.empty());
}

TEST_CASE("a finished recording with a corrupt journal stays listed",
          "[recording]") {
    temp_root env;
    mano::engine::core::task_pool pool(1);

    const std::string directory =
        make_recording(env.root, seed_of("corrupt-journal", 2000, 500));

    event chat;
    chat.time_ms = 100;
    chat.kind = event_kind::Chat;
    chat.chat.speaker = 1;
    chat.chat.scene = 0;
    chat.chat.text = "hello";

    const std::string journal =
        std::string("not json\n") + recording::encode_event(chat);

    REQUIRE(file::write_text(file::join(directory, recording::events_name),
                             journal));

    std::vector<event> events;
    std::string journal_error;

    REQUIRE_FALSE(recording::read_events(
        file::join(directory, recording::events_name), events, journal_error));

    // Listing trusts the manifest alone: a corrupt journal is reported only
    // when the recording is actually opened.
    recording::library library(env.root, pool);
    rescan(library);

    REQUIRE(library.entries().size() == 1);
    REQUIRE(library.consume_changed());

    const recording_info &entry = library.entries().front();
    REQUIRE(entry.playable);
    REQUIRE(entry.error.empty());
}

TEST_CASE("prune keeps recordings within the count limit", "[recording]") {
    temp_root env;

    std::vector<std::string> directories;

    for (std::size_t index = 0; index < recording::max_recordings + 2;
         ++index) {
        const std::string name = "rec" + std::to_string(index);

        directories.push_back(make_recording(
            env.root,
            seed_of(name, static_cast<std::int64_t>(1000 + index * 1000),
                    100)));
    }

    const std::string &keep = directories.front();

    recording::prune_recordings(env.root, keep);

    REQUIRE(directory_exists(keep));
    REQUIRE(directory_exists(directories.back()));
    REQUIRE_FALSE(directory_exists(directories[1]));
    REQUIRE_FALSE(directory_exists(directories[2]));
    REQUIRE(count_subdirectories(env.root) == recording::max_recordings);
}

TEST_CASE("prune trims to the byte limit and keeps the newest recording",
          "[recording]") {
    temp_root env;

    const std::string keep =
        make_recording(env.root, seed_of("keep", 1000, 100));

    const std::string middle =
        make_recording(env.root, seed_of("middle", 2000, 100));

    const std::string newest =
        make_recording(env.root, seed_of("newest", 3000, 100));

    if (!has_capacity(env.root, recording::max_total_bytes +
                                    256ULL * 1024ULL * 1024ULL)) {
        SKIP("not enough free disk space for the byte-limit test");
    }

    REQUIRE(add_large_asset(keep, recording::max_total_bytes + 1));

    recording::prune_recordings(env.root, keep);

    REQUIRE(directory_exists(keep));
    REQUIRE_FALSE(directory_exists(middle));
    REQUIRE(directory_exists(newest));
    REQUIRE(count_subdirectories(env.root) == 2);

    recording::prune_recordings(env.root, "");

    REQUIRE_FALSE(directory_exists(keep));
    REQUIRE(directory_exists(newest));
    REQUIRE(count_subdirectories(env.root) == 1);
}

TEST_CASE("prune_short removes only completed recordings under three minutes",
          "[recording]") {
    temp_root env;
    mano::engine::core::task_pool pool(1);

    const std::string short_one =
        make_recording(env.root, seed_of("short", 1000, 179999));

    const std::string exact =
        make_recording(env.root, seed_of("exact", 2000, 180000));

    const std::string long_one =
        make_recording(env.root, seed_of("long", 3000, 180001));

    const std::string protected_short =
        make_recording(env.root, seed_of("protected", 4000, 1000));

    recording_seed unfinished_seed = seed_of("unfinished", 5000, 1000);
    unfinished_seed.finalize = false;
    const std::string unfinished = make_recording(env.root, unfinished_seed);

    recording_seed no_manifest_seed = seed_of("no-manifest", 6000, 1000);
    no_manifest_seed.write_manifest = false;
    const std::string no_manifest = make_recording(env.root, no_manifest_seed);

    recording::library library(env.root, pool);
    library.prune_short({protected_short});
    REQUIRE(library.busy());
    wait_idle(library);

    REQUIRE_FALSE(library.busy());
    REQUIRE_FALSE(directory_exists(short_one));
    REQUIRE(directory_exists(exact));
    REQUIRE(directory_exists(long_one));
    REQUIRE(directory_exists(protected_short));
    REQUIRE(directory_exists(unfinished));
    REQUIRE(directory_exists(no_manifest));

    REQUIRE(index_of(library.entries(), "short") == library.entries().size());
    REQUIRE(index_of(library.entries(), "exact") < library.entries().size());
    REQUIRE(index_of(library.entries(), "long") < library.entries().size());

    REQUIRE(index_of(library.entries(), "protected") <
            library.entries().size());

    REQUIRE_FALSE(library.take_result().ready);
    REQUIRE(library.consume_changed());
}

TEST_CASE("a queued refresh lists the library after an earlier sweep",
          "[recording]") {
    temp_root env;
    mano::engine::core::task_pool pool(1);

    const std::string short_one =
        make_recording(env.root, seed_of("short", 1000, 1000));

    const std::string long_one =
        make_recording(env.root, seed_of("long", 2000, 180000));

    recording::library library(env.root, pool);
    library.prune_short({});
    library.refresh();
    wait_idle(library);

    REQUIRE_FALSE(directory_exists(short_one));
    REQUIRE(directory_exists(long_one));
    REQUIRE(index_of(library.entries(), "short") == library.entries().size());
    REQUIRE(index_of(library.entries(), "long") < library.entries().size());
}

TEST_CASE("recording library validates and applies renames", "[recording]") {
    temp_root env;
    mano::engine::core::task_pool pool(1);

    const std::string alpha =
        make_recording(env.root, seed_of("alpha", 1000, 100));

    make_recording(env.root, seed_of("beta", 2000, 100));

    recording::library library(env.root, pool);
    rescan(library);
    REQUIRE(library.entries().size() == 2);
    REQUIRE(library.consume_changed());

    const std::size_t alpha_index = index_of(library.entries(), "alpha");
    REQUIRE(alpha_index < library.entries().size());

    library.rename(alpha_index, "   ");
    auto result = finish(library);
    REQUIRE(result.ready);
    REQUIRE_FALSE(result.ok);

    REQUIRE(result.message ==
            std::string(mano::engine::i18n::tr(keys::errNameEmpty)));

    library.rename(alpha_index, "nested/name");
    result = finish(library);
    REQUIRE_FALSE(result.ok);

    REQUIRE(result.message ==
            std::string(mano::engine::i18n::tr(keys::packageErrorFormat)));

    library.rename(alpha_index, "..");
    result = finish(library);
    REQUIRE_FALSE(result.ok);

    REQUIRE(result.message ==
            std::string(mano::engine::i18n::tr(keys::packageErrorFormat)));

    library.rename(alpha_index, "BETA");
    result = finish(library);
    REQUIRE_FALSE(result.ok);

    REQUIRE(result.message ==
            std::string(mano::engine::i18n::tr(keys::packageErrorConflict)));

    REQUIRE(directory_exists(alpha));

    library.rename(alpha_index, "  gamma  ");
    REQUIRE(library.busy());
    result = finish(library);
    REQUIRE(result.ready);
    REQUIRE(result.ok);
    REQUIRE(result.message.empty());
    REQUIRE(library.busy() == false);
    REQUIRE(library.consume_changed());
    REQUIRE_FALSE(directory_exists(alpha));

    const std::string gamma = file::join(env.root, "gamma");
    REQUIRE(directory_exists(gamma));
    REQUIRE(index_of(library.entries(), "gamma") < library.entries().size());
    REQUIRE(index_of(library.entries(), "alpha") == library.entries().size());

    manifest meta;
    std::string error;
    REQUIRE(recording::read_manifest(gamma, meta, error));
    REQUIRE(meta.name == "gamma");

    library.rename(999, "delta");
    result = finish(library);
    REQUIRE_FALSE(result.ok);

    REQUIRE(result.message ==
            std::string(mano::engine::i18n::tr(keys::recordingErrorOpen)));
}

TEST_CASE("recording library deletes a recording directory", "[recording]") {
    temp_root env;
    mano::engine::core::task_pool pool(1);

    const std::string alpha =
        make_recording(env.root, seed_of("alpha", 1000, 100));

    const std::string beta =
        make_recording(env.root, seed_of("beta", 2000, 100));

    recording::library library(env.root, pool);
    rescan(library);
    REQUIRE(library.entries().size() == 2);
    REQUIRE(library.consume_changed());

    const std::size_t beta_index = index_of(library.entries(), "beta");
    REQUIRE(beta_index < library.entries().size());

    library.remove(beta_index);
    REQUIRE(library.busy());
    auto result = finish(library);
    REQUIRE(result.ready);
    REQUIRE(result.ok);
    REQUIRE(result.message.empty());
    REQUIRE(library.consume_changed());
    REQUIRE_FALSE(directory_exists(beta));
    REQUIRE(library.entries().size() == 1);
    REQUIRE(library.entries()[0].name == "alpha");

    library.remove(5);
    result = finish(library);
    REQUIRE_FALSE(result.ok);

    REQUIRE(result.message ==
            std::string(mano::engine::i18n::tr(keys::recordingErrorOpen)));

    library.remove(0);
    result = finish(library);
    REQUIRE(result.ok);
    REQUIRE(library.entries().empty());
    REQUIRE_FALSE(directory_exists(alpha));
}

TEST_CASE("recording packages export and import round trip", "[recording]") {
    temp_root source;

    const std::string package_path =
        file::join(source.base, "session.manorecord");

    {
        mano::engine::core::task_pool pool(1);

        const std::string session =
            make_recording(source.root, seed_of("session", 4000, 2500));

        recording::library library(source.root, pool);
        rescan(library);
        REQUIRE(library.entries().size() == 1);

        library.export_package(0, package_path);
        REQUIRE(library.busy());
        const recording::library_result result = finish(library);
        REQUIRE(result.ready);
        REQUIRE(result.ok);
        REQUIRE(result.message.empty());
        REQUIRE(file::exists(package_path));
        REQUIRE(directory_exists(session));
    }

    {
        temp_root target;
        mano::engine::core::task_pool pool(1);

        recording::library library(target.root, pool);
        rescan(library);
        REQUIRE(library.entries().empty());

        std::vector<std::string> old_directories;

        for (std::size_t index = 0; index < recording::max_recordings;
             ++index) {
            const std::string name = "old" + std::to_string(index);

            old_directories.push_back(make_recording(
                target.root,
                seed_of(name, static_cast<std::int64_t>(1000 + index * 1000),
                        100)));
        }

        library.import_package(package_path);
        REQUIRE(library.busy());
        auto result = finish(library);
        REQUIRE(result.ready);
        REQUIRE(result.ok);
        REQUIRE(result.message.empty());
        REQUIRE(library.entries().size() == recording::max_recordings);
        REQUIRE_FALSE(directory_exists(old_directories.front()));

        const std::size_t imported_index =
            index_of(library.entries(), "session");

        REQUIRE(imported_index < library.entries().size());

        const recording_info &imported = library.entries()[imported_index];
        REQUIRE(imported.playable);
        REQUIRE(imported.meta.start_ms == 4000);
        REQUIRE(imported.meta.duration_ms == 2500);

        library.import_package(file::join(source.base, "missing.manorecord"));
        result = finish(library);
        REQUIRE_FALSE(result.ok);
        REQUIRE_FALSE(result.message.empty());

        library.export_package(999,
                               file::join(target.base, "invalid.manorecord"));

        result = finish(library);
        REQUIRE_FALSE(result.ok);

        REQUIRE(result.message ==
                std::string(mano::engine::i18n::tr(keys::recordingErrorOpen)));
    }
}
