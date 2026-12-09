#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/archive.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/recording/manifest.h"
#include "manotete/game/recording/package.h"
#include "manotete/game/recording/paths.h"
#include "manotete/tests/test_files.h"
#include "manotete/tests/test_i18n.h"
#include "manotete/tests/test_recording.h"
#include "manotete/tests/test_temp_dir.h"

namespace {

namespace fs = std::filesystem;
using json = nlohmann::ordered_json;
using manotete::engine::platform::file::native_path;
using manotete::game::recording::export_archive;
using manotete::game::recording::format_version;
using manotete::game::recording::import_archive;
using manotete::game::recording::read_manifest;
using manotete::game::recording::write_manifest;
using manotete::tests::localized;
using manotete::tests::sample_manifest;
using manotete::tests::temp_dir;
using manotete::tests::to_bytes;
using manotete::tests::write_binary;
using manotete::tests::write_file;

std::vector<std::uint8_t> read_binary(const std::string &path) {
    try {
        return manotete::engine::platform::file::read(path);
    } catch (const std::exception &) {
        return {};
    }
}

std::vector<std::pair<std::string, std::vector<std::uint8_t>>>
read_tree(const std::string &root) {
    std::vector<std::pair<std::string, std::vector<std::uint8_t>>> result;
    const fs::path base = native_path(root);

    for (const fs::directory_entry &entry :
         fs::recursive_directory_iterator(base)) {
        if (!entry.is_regular_file()) {
            continue;
        }

        const fs::path relative = entry.path().lexically_relative(base);
        const std::u8string text = relative.generic_u8string();

        const std::string name(reinterpret_cast<const char *>(text.data()),
                               text.size());

        result.emplace_back(name, read_binary(entry.path().string()));
    }

    std::sort(result.begin(), result.end(),
              [](const auto &left, const auto &right) {
                  return left.first < right.first;
              });

    return result;
}

std::size_t directory_entries(const std::string &path) {
    std::error_code error;
    std::size_t count = 0;

    for (fs::directory_iterator iterator(native_path(path), error);
         !error && iterator != fs::directory_iterator();
         iterator.increment(error)) {
        ++count;
    }

    return count;
}

std::vector<std::uint8_t> counted_bytes(std::size_t count, std::size_t scale) {
    std::vector<std::uint8_t> bytes(count);
    std::size_t index = 0;

    std::generate(bytes.begin(), bytes.end(), [&index, scale] {
        return static_cast<std::uint8_t>((index++ * scale) % 256);
    });

    return bytes;
}

std::vector<std::uint8_t> manifest_entry(const std::string &name,
                                         int version = format_version) {
    json meta;
    meta["format_version"] = version;
    meta["name"] = name;
    return to_bytes(meta.dump(2));
}

} // namespace

TEST_CASE("recording packages round trip files and content", "[recording]") {
    const temp_dir workspace_temp;
    const std::string &workspace = workspace_temp.path();
    const std::string directory = workspace + "/recording";
    const std::string archive = workspace + "/recording.manoteterecord";
    const auto meta = sample_manifest();
    std::string error;
    REQUIRE(write_manifest(directory, meta, error));
    REQUIRE(error.empty());

    write_file(directory + "/map.json", "{\"id\":\"map_001\"}");
    write_file(directory + "/characters.jsonl", "{\"id\":\"character_001\"}\n");
    write_file(directory + "/events.jsonl", "{\"t\":1,\"k\":\"chat\"}\n");
    write_file(directory + "/done", "done");
    write_binary(directory + "/assets/image.webp", counted_bytes(256, 1));

    write_binary(directory + "/assets/music/theme.ogg",
                 counted_bytes(1500 * 1024, 31));

    write_binary(directory + "/voices/v001.mp3", to_bytes("voice data"));
    std::error_code directory_error;

    fs::create_directories(native_path(directory + "/assets/empty"),
                           directory_error);

    REQUIRE_FALSE(directory_error);
    const auto expected = read_tree(directory);
    REQUIRE(expected.size() == 8);
    REQUIRE(export_archive(directory, archive, error));
    REQUIRE(error.empty());
    REQUIRE(manotete::engine::platform::file::exists(archive));
    REQUIRE(manotete::engine::platform::file::size(archive).value_or(0) > 0);
    const temp_dir target_temp;
    const std::string &target = target_temp.path();
    std::string imported;
    REQUIRE(import_archive(archive, target, imported, error));
    REQUIRE(error.empty());
    REQUIRE(imported == target + "/session");
    REQUIRE(read_tree(imported) == expected);
    REQUIRE(fs::is_directory(native_path(imported + "/assets/empty")));
    manotete::game::recording::manifest loaded;
    REQUIRE(read_manifest(imported, loaded, error));
    REQUIRE(loaded.name == meta.name);
    REQUIRE(loaded.map_id == meta.map_id);
    REQUIRE(loaded.start_ms == meta.start_ms);
    std::string second;
    REQUIRE(import_archive(archive, target, second, error));
    REQUIRE(error.empty());
    REQUIRE(second == target + "/session (2)");
    REQUIRE(read_tree(second) == expected);
    REQUIRE(export_archive(directory, archive, error));
    REQUIRE(error.empty());
}

TEST_CASE("recording package import keeps a case-insensitive name apart",
          "[recording]") {
    const temp_dir workspace_temp;
    const std::string &workspace = workspace_temp.path();
    const temp_dir target_temp;
    const std::string &target = target_temp.path();
    write_file(target + "/Foo/keep.txt", "keep");
    const std::string archive = workspace + "/case.manoteterecord";

    REQUIRE(manotete::engine::platform::archive::write(
        archive, {{"manifest.json", manifest_entry("foo")},
                  {"events.jsonl", to_bytes("{}\n")}}));

    std::string imported;
    std::string error;
    REQUIRE(import_archive(archive, target, imported, error));
    REQUIRE(error.empty());
    REQUIRE(imported == target + "/foo (2)");
    REQUIRE(read_binary(target + "/Foo/keep.txt") == to_bytes("keep"));
    REQUIRE(read_binary(imported + "/events.jsonl") == to_bytes("{}\n"));
    REQUIRE(directory_entries(target) == 2);
}

TEST_CASE("recording package import rejects duplicate entries", "[recording]") {
    const temp_dir workspace_temp;
    const std::string &workspace = workspace_temp.path();
    const temp_dir target_temp;
    const std::string &target = target_temp.path();
    const auto manifest = manifest_entry("duplicate");
    std::string imported;
    std::string error;
    const std::string repeated = workspace + "/repeated.manoteterecord";

    REQUIRE(manotete::engine::platform::archive::write(
        repeated, {{"manifest.json", manifest}, {"manifest.json", manifest}}));

    REQUIRE_FALSE(import_archive(repeated, target, imported, error));

    REQUIRE(error ==
            localized(manotete::engine::i18n::key::packageErrorFormat));

    REQUIRE(imported.empty());
    REQUIRE(directory_entries(target) == 0);
    const std::string cased = workspace + "/cased.manoteterecord";

    REQUIRE(manotete::engine::platform::archive::write(
        cased, {{"manifest.json", manifest},
                {"events.jsonl", to_bytes("{}\n")},
                {"Events.jsonl", to_bytes("{}\n")}}));

    REQUIRE_FALSE(import_archive(cased, target, imported, error));

    REQUIRE(error ==
            localized(manotete::engine::i18n::key::packageErrorFormat));

    REQUIRE(imported.empty());
    REQUIRE(directory_entries(target) == 0);
}

TEST_CASE("recording package import failure leaves existing recordings alone",
          "[recording]") {
    const temp_dir workspace_temp;
    const std::string &workspace = workspace_temp.path();
    const temp_dir target_temp;
    const std::string &target = target_temp.path();
    write_file(target + "/existing/keep.txt", "keep");
    const auto existing = read_tree(target + "/existing");
    const std::string archive = workspace + "/partial.manoteterecord";

    REQUIRE(manotete::engine::platform::archive::write(
        archive, {{"manifest.json", manifest_entry("session")},
                  {"assets", to_bytes("not a directory")},
                  {"assets/image.webp", to_bytes("image")}}));

    std::string imported;
    std::string error;
    REQUIRE_FALSE(import_archive(archive, target, imported, error));

    REQUIRE(error ==
            localized(manotete::engine::i18n::key::packageErrorImport));

    REQUIRE(imported.empty());
    REQUIRE(directory_entries(target) == 1);
    REQUIRE(read_tree(target + "/existing") == existing);

    REQUIRE_FALSE(
        manotete::engine::platform::file::exists(target + "/session"));
}

TEST_CASE("recording package export refuses a missing directory",
          "[recording]") {
    const temp_dir workspace_temp;
    const std::string &workspace = workspace_temp.path();
    const std::string archive = workspace + "/missing.manoteterecord";
    std::string error;
    REQUIRE_FALSE(export_archive(workspace + "/nowhere", archive, error));
    REQUIRE(error == localized(manotete::engine::i18n::key::packageErrorOpen));
}

TEST_CASE("recording package import rejects traversal entries", "[recording]") {
    const temp_dir workspace_temp;
    const std::string &workspace = workspace_temp.path();
    const std::string archive = workspace + "/evil.manoteterecord";

    REQUIRE(manotete::engine::platform::archive::write(
        archive, {{"manifest.json", manifest_entry("evilrec")},
                  {"../evil.txt", to_bytes("evil")}}));

    const temp_dir target_temp;
    const std::string &target = target_temp.path();
    std::string imported;
    std::string error;
    REQUIRE_FALSE(import_archive(archive, target, imported, error));

    REQUIRE(error ==
            localized(manotete::engine::i18n::key::packageErrorFormat));

    REQUIRE(imported.empty());
    REQUIRE(directory_entries(target) == 0);

    REQUIRE_FALSE(
        manotete::engine::platform::file::exists(target + "/evilrec"));

    REQUIRE_FALSE(
        manotete::engine::platform::file::exists(target + "/evil.txt"));
}

TEST_CASE("recording package import validates the manifest", "[recording]") {
    const temp_dir workspace_temp;
    const std::string &workspace = workspace_temp.path();
    const temp_dir target_temp;
    const std::string &target = target_temp.path();
    std::string imported;
    std::string error;
    const std::string missing_manifest = workspace + "/missing.manoteterecord";

    REQUIRE(manotete::engine::platform::archive::write(
        missing_manifest, {{"events.jsonl", to_bytes("{}\n")}}));

    REQUIRE_FALSE(import_archive(missing_manifest, target, imported, error));

    REQUIRE(error ==
            localized(manotete::engine::i18n::key::packageErrorFormat));

    REQUIRE(directory_entries(target) == 0);
    const std::string wrong_version = workspace + "/wrong.manoteterecord";

    REQUIRE(manotete::engine::platform::archive::write(
        wrong_version,
        {{"manifest.json", manifest_entry("wrongrec", format_version + 1)},
         {"events.jsonl", to_bytes("")}}));

    REQUIRE_FALSE(import_archive(wrong_version, target, imported, error));

    REQUIRE(error ==
            localized(manotete::engine::i18n::key::packageErrorFormat));

    REQUIRE(directory_entries(target) == 0);
    const std::string invalid_name = workspace + "/invalid.manoteterecord";

    REQUIRE(manotete::engine::platform::archive::write(
        invalid_name, {{"manifest.json", manifest_entry("../outside")}}));

    REQUIRE_FALSE(import_archive(invalid_name, target, imported, error));

    REQUIRE(error ==
            localized(manotete::engine::i18n::key::packageErrorFormat));

    REQUIRE(directory_entries(target) == 0);
    const std::string broken = workspace + "/broken.manoteterecord";
    write_file(broken, "this is not a zip archive");
    REQUIRE_FALSE(import_archive(broken, target, imported, error));
    REQUIRE(error == localized(manotete::engine::i18n::key::packageErrorOpen));
    REQUIRE(imported.empty());
}
