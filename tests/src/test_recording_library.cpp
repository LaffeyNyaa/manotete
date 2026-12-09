#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/core/task.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/recording/event.h"
#include "manotete/game/recording/journal.h"
#include "manotete/game/recording/library.h"
#include "manotete/game/recording/manifest.h"
#include "manotete/game/recording/package.h"
#include "manotete/game/recording/paths.h"
#include "manotete/game/recording/recorder.h"
#include "manotete/tests/test_temp_dir.h"

namespace {

namespace recording = manotete::game::recording;
namespace keys = manotete::engine::i18n::key;
namespace file = manotete::engine::platform::file;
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
        base = manotete::tests::make_temp_dir();
        root = recording::recordings_root(base);
        std::error_code error;
        fs::create_directories(file::native_path(root), error);
        REQUIRE_FALSE(error);
    }

    ~temp_root() { manotete::tests::remove_temp_dir(base); }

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

event make_chat(std::uint64_t time_ms, std::uint32_t speaker,
                std::int32_t scene, std::string text) {
    event value;
    value.time_ms = time_ms;
    value.kind = event_kind::Chat;
    value.chat.speaker = speaker;
    value.chat.scene = scene;
    value.chat.text = std::move(text);
    return value;
}

void append_journal_event(const std::string &directory, std::uint64_t time_ms) {
    std::vector<std::string> lines;
    lines.push_back(recording::encode_event(make_chat(time_ms, 2, 0, "later")));

    REQUIRE(recording::append_events(
        file::join(directory, recording::events_name), lines));
}

void write_journal(const std::string &directory, std::uint64_t last_ms) {
    std::vector<std::string> lines;
    lines.push_back(recording::encode_event(make_chat(0, 1, 0, "hello")));

    if (last_ms > 0) {
        lines.push_back(
            recording::encode_event(make_chat(last_ms, 1, 0, "goodbye")));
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
            static_cast<int>(manotete::game::net::protocol_version);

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

std::string make_recording(const std::string &root, const std::string &name,
                           std::int64_t start_ms, std::uint64_t duration_ms) {
    return make_recording(root, seed_of(name, start_ms, duration_ms));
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

bool has_entry(const recording::library &library, const std::string &name) {
    const std::vector<recording_info> &entries = library.entries();
    return index_of(entries, name) < entries.size();
}

const recording_info &entry_named(const recording::library &library,
                                  const std::string &name) {
    const std::vector<recording_info> &entries = library.entries();
    const std::size_t index = index_of(entries, name);
    REQUIRE(index < entries.size());
    return entries[index];
}

} // namespace

TEST_CASE("recording library lists playable recordings", "[recording]") {
    temp_root env;
    manotete::engine::core::task_pool pool(1);
    make_recording(env.root, "newer", 2000, 500);
    make_recording(env.root, "older", 1000, 300);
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
    manotete::engine::core::task_pool pool(1);

    const std::string finished =
        make_recording(env.root, "finished", 1000, 100);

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
    REQUIRE_FALSE(entry_named(library, "finished").meta.recovered);

    const recording_info &interrupted_entry =
        entry_named(library, "interrupted");

    REQUIRE(interrupted_entry.playable);
    REQUIRE(interrupted_entry.meta.recovered);
    REQUIRE(interrupted_entry.meta.duration_ms == 4000);
    REQUIRE(interrupted_entry.meta.end_ms == 9000);
    REQUIRE(file::exists(file::join(interrupted, recording::done_name)));

    const recording_info &missing_entry =
        entry_named(library, "missing-manifest");

    REQUIRE(missing_entry.playable);
    REQUIRE(missing_entry.meta.recovered);
    REQUIRE(missing_entry.meta.start_ms == 0);
    REQUIRE(missing_entry.meta.duration_ms == 3000);
    REQUIRE(missing_entry.meta.end_ms == 3000);
    REQUIRE(missing_entry.meta.room_name.empty());
    REQUIRE(missing_entry.meta.map_name.empty());
    REQUIRE(file::exists(file::join(missing, recording::done_name)));

    const recording_info &damaged_entry =
        entry_named(library, "damaged-manifest");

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
    manotete::engine::core::task_pool pool(1);
    recording_seed future_seed = seed_of("future", 2000, 500);
    future_seed.format = recording::format_version + 1;
    const std::string future = make_recording(env.root, future_seed);
    make_recording(env.root, "current", 1000, 500);
    recording::library library(env.root, pool);
    rescan(library);
    REQUIRE(library.entries().size() == 2);
    const recording_info &future_entry = entry_named(library, "future");
    REQUIRE_FALSE(future_entry.playable);

    REQUIRE(future_entry.error == std::string(manotete::engine::i18n::tr(
                                      keys::recordingErrorVersion)));

    REQUIRE(directory_exists(future));
    const recording_info &current_entry = entry_named(library, "current");
    REQUIRE(current_entry.playable);
    REQUIRE(current_entry.error.empty());
}

TEST_CASE("a finished recording with a corrupt journal stays listed",
          "[recording]") {
    temp_root env;
    manotete::engine::core::task_pool pool(1);

    const std::string directory =
        make_recording(env.root, "corrupt-journal", 2000, 500);

    const event chat = make_chat(100, 1, 0, "hello");

    const std::string journal =
        std::string("not json\n") + recording::encode_event(chat);

    REQUIRE(file::write_text(file::join(directory, recording::events_name),
                             journal));

    std::vector<event> events;
    std::string journal_error;

    REQUIRE_FALSE(recording::read_events(
        file::join(directory, recording::events_name), events, journal_error));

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
        directories.push_back(make_recording(
            env.root, "rec" + std::to_string(index),
            static_cast<std::int64_t>(1000 + index * 1000), 100));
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
    const std::string keep = make_recording(env.root, "keep", 1000, 100);
    const std::string middle = make_recording(env.root, "middle", 2000, 100);
    const std::string newest = make_recording(env.root, "newest", 3000, 100);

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
    manotete::engine::core::task_pool pool(1);

    const std::string short_one =
        make_recording(env.root, "short", 1000, 179999);

    const std::string exact = make_recording(env.root, "exact", 2000, 180000);
    const std::string long_one = make_recording(env.root, "long", 3000, 180001);

    const std::string protected_short =
        make_recording(env.root, "protected", 4000, 1000);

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
    REQUIRE_FALSE(has_entry(library, "short"));
    REQUIRE(has_entry(library, "exact"));
    REQUIRE(has_entry(library, "long"));
    REQUIRE(has_entry(library, "protected"));
    REQUIRE_FALSE(library.take_result().ready);
    REQUIRE(library.consume_changed());
}

TEST_CASE("a queued refresh lists the library after an earlier sweep",
          "[recording]") {
    temp_root env;
    manotete::engine::core::task_pool pool(1);
    const std::string short_one = make_recording(env.root, "short", 1000, 1000);
    const std::string long_one = make_recording(env.root, "long", 2000, 180000);
    recording::library library(env.root, pool);
    library.prune_short({});
    library.refresh();
    wait_idle(library);
    REQUIRE_FALSE(directory_exists(short_one));
    REQUIRE(directory_exists(long_one));
    REQUIRE_FALSE(has_entry(library, "short"));
    REQUIRE(has_entry(library, "long"));
}

TEST_CASE("recording library validates and applies renames", "[recording]") {
    temp_root env;
    manotete::engine::core::task_pool pool(1);
    const std::string alpha = make_recording(env.root, "alpha", 1000, 100);
    make_recording(env.root, "beta", 2000, 100);
    recording::library library(env.root, pool);
    rescan(library);
    REQUIRE(library.entries().size() == 2);
    REQUIRE(library.consume_changed());
    const std::size_t alpha_index = index_of(library.entries(), "alpha");
    REQUIRE(alpha_index < library.entries().size());

    const std::vector<std::pair<std::string, std::string_view>> invalid_renames{
        {"   ", keys::errNameEmpty},
        {"nested/name", keys::packageErrorFormat},
        {"..", keys::packageErrorFormat},
        {"BETA", keys::packageErrorConflict}};

    for (const auto &[new_name, message_key] : invalid_renames) {
        library.rename(alpha_index, new_name);
        const auto result = finish(library);
        REQUIRE(result.ready);
        REQUIRE_FALSE(result.ok);

        REQUIRE(result.message ==
                std::string(manotete::engine::i18n::tr(message_key)));
    }

    REQUIRE(directory_exists(alpha));
    library.rename(alpha_index, "  gamma  ");
    REQUIRE(library.busy());
    auto result = finish(library);
    REQUIRE(result.ready);
    REQUIRE(result.ok);
    REQUIRE(result.message.empty());
    REQUIRE_FALSE(library.busy());
    REQUIRE(library.consume_changed());
    REQUIRE_FALSE(directory_exists(alpha));
    const std::string gamma = file::join(env.root, "gamma");
    REQUIRE(directory_exists(gamma));
    REQUIRE(has_entry(library, "gamma"));
    REQUIRE_FALSE(has_entry(library, "alpha"));
    manifest meta;
    std::string error;
    REQUIRE(recording::read_manifest(gamma, meta, error));
    REQUIRE(meta.name == "gamma");
    library.rename(999, "delta");
    result = finish(library);
    REQUIRE_FALSE(result.ok);

    REQUIRE(result.message ==
            std::string(manotete::engine::i18n::tr(keys::recordingErrorOpen)));
}

TEST_CASE("recording library deletes a recording directory", "[recording]") {
    temp_root env;
    manotete::engine::core::task_pool pool(1);
    const std::string alpha = make_recording(env.root, "alpha", 1000, 100);
    const std::string beta = make_recording(env.root, "beta", 2000, 100);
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
            std::string(manotete::engine::i18n::tr(keys::recordingErrorOpen)));

    library.remove(0);
    result = finish(library);
    REQUIRE(result.ok);
    REQUIRE(library.entries().empty());
    REQUIRE_FALSE(directory_exists(alpha));
}

TEST_CASE("recording packages export and import round trip", "[recording]") {
    temp_root source;

    const std::string package_path =
        file::join(source.base, "session.manoteterecord");

    {
        manotete::engine::core::task_pool pool(1);

        const std::string session =
            make_recording(source.root, "session", 4000, 2500);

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
        manotete::engine::core::task_pool pool(1);
        recording::library library(target.root, pool);
        rescan(library);
        REQUIRE(library.entries().empty());
        std::vector<std::string> old_directories;

        for (std::size_t index = 0; index < recording::max_recordings;
             ++index) {
            old_directories.push_back(make_recording(
                target.root, "old" + std::to_string(index),
                static_cast<std::int64_t>(1000 + index * 1000), 100));
        }

        library.import_package(package_path);
        REQUIRE(library.busy());
        auto result = finish(library);
        REQUIRE(result.ready);
        REQUIRE(result.ok);
        REQUIRE(result.message.empty());
        REQUIRE(library.entries().size() == recording::max_recordings);
        REQUIRE_FALSE(directory_exists(old_directories.front()));
        const recording_info &imported = entry_named(library, "session");
        REQUIRE(imported.playable);
        REQUIRE(imported.meta.start_ms == 4000);
        REQUIRE(imported.meta.duration_ms == 2500);

        library.import_package(
            file::join(source.base, "missing.manoteterecord"));

        result = finish(library);
        REQUIRE_FALSE(result.ok);
        REQUIRE_FALSE(result.message.empty());

        library.export_package(
            999, file::join(target.base, "invalid.manoteterecord"));

        result = finish(library);
        REQUIRE_FALSE(result.ok);

        REQUIRE(result.message == std::string(manotete::engine::i18n::tr(
                                      keys::recordingErrorOpen)));
    }
}
