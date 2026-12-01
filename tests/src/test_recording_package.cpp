#include "mano/game/recording/package.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include "mano/engine/i18n/locale.h"
#include "mano/engine/platform/archive.h"
#include "mano/engine/platform/file.h"
#include "mano/game/recording/manifest.h"
#include "mano/game/recording/paths.h"

#include "mano/tests/test_temp_dir.h"

namespace {

namespace fs = std::filesystem;

using json = nlohmann::ordered_json;

using mano::engine::platform::file::native_path;

using mano::game::recording::export_archive;
using mano::game::recording::import_archive;
using mano::game::recording::read_manifest;
using mano::game::recording::write_manifest;

std::string localized(std::string_view key) {
    return std::string(mano::engine::i18n::tr(key));
}

std::vector<std::uint8_t> to_bytes(std::string_view text) {
    return std::vector<std::uint8_t>(text.begin(), text.end());
}

void ensure_parent(const std::string &path) {
    const std::size_t slash = path.find_last_of("/\\");

    if (slash == std::string::npos) {
        return;
    }

    std::error_code error;
    fs::create_directories(native_path(path.substr(0, slash)), error);
    REQUIRE_FALSE(error);
}

void write_binary(const std::string &path,
                  const std::vector<std::uint8_t> &bytes) {
    ensure_parent(path);

    REQUIRE(
        mano::engine::platform::file::write(path, bytes.data(), bytes.size()));
}

void write_text(const std::string &path, std::string_view text) {
    ensure_parent(path);
    REQUIRE(mano::engine::platform::file::write_text(path, text));
}

std::vector<std::uint8_t> read_binary(const std::string &path) {
    try {
        return mano::engine::platform::file::read(path);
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

mano::game::recording::manifest sample_manifest() {
    mano::game::recording::manifest value;
    value.format_version = mano::game::recording::format_version;
    value.protocol_version = 6;
    value.name = "session";
    value.room_name = "room one";
    value.map_id = "map_001";
    value.map_name = "Sunset Hall";
    value.start_ms = 1700000000123;
    value.end_ms = 1700000045123;
    value.duration_ms = 45000;
    value.thumbnail = "maps/map_001/thumbnail.webp";
    value.voice_synthesis = false;
    value.recovered = false;
    return value;
}

} // namespace

TEST_CASE("recording packages round trip files and content", "[recording]") {
    const std::string workspace = mano::tests::make_temp_dir();
    const std::string directory = workspace + "/recording";
    const std::string archive = workspace + "/recording.manorecord";

    const mano::game::recording::manifest meta = sample_manifest();
    std::string error;

    REQUIRE(write_manifest(directory, meta, error));
    REQUIRE(error.empty());

    write_text(directory + "/map.json", "{\"id\":\"map_001\"}");
    write_text(directory + "/characters.jsonl", "{\"id\":\"character_001\"}\n");
    write_text(directory + "/events.jsonl", "{\"t\":1,\"k\":\"chat\"}\n");
    write_text(directory + "/done", "done");

    std::vector<std::uint8_t> image(256);

    for (std::size_t index = 0; index < image.size(); ++index) {
        image[index] = static_cast<std::uint8_t>(index);
    }

    write_binary(directory + "/assets/image.webp", image);

    std::vector<std::uint8_t> music(1500 * 1024);

    for (std::size_t index = 0; index < music.size(); ++index) {
        music[index] = static_cast<std::uint8_t>((index * 31) % 256);
    }

    write_binary(directory + "/assets/music/theme.ogg", music);
    write_binary(directory + "/voices/v001.mp3", to_bytes("voice data"));

    std::error_code directory_error;

    fs::create_directories(native_path(directory + "/assets/empty"),
                           directory_error);

    REQUIRE_FALSE(directory_error);

    const auto expected = read_tree(directory);

    REQUIRE(expected.size() == 8);
    REQUIRE(export_archive(directory, archive, error));
    REQUIRE(error.empty());
    REQUIRE(mano::engine::platform::file::exists(archive));

    REQUIRE(mano::engine::platform::file::size(archive).value_or(0) > 0);

    const std::string target = mano::tests::make_temp_dir();
    std::string imported;

    REQUIRE(import_archive(archive, target, imported, error));
    REQUIRE(error.empty());
    REQUIRE(imported == target + "/session");
    REQUIRE(read_tree(imported) == expected);

    REQUIRE(fs::is_directory(native_path(imported + "/assets/empty")));

    mano::game::recording::manifest loaded;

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

    mano::tests::remove_temp_dir(workspace);
    mano::tests::remove_temp_dir(target);
}

TEST_CASE("recording package export refuses a missing directory",
          "[recording]") {
    const std::string workspace = mano::tests::make_temp_dir();
    const std::string archive = workspace + "/missing.manorecord";
    std::string error;

    REQUIRE_FALSE(export_archive(workspace + "/nowhere", archive, error));

    REQUIRE(error == localized(mano::engine::i18n::key::packageErrorOpen));

    mano::tests::remove_temp_dir(workspace);
}

TEST_CASE("recording package import rejects traversal entries", "[recording]") {
    const std::string workspace = mano::tests::make_temp_dir();
    const std::string archive = workspace + "/evil.manorecord";

    json meta;
    meta["format_version"] = mano::game::recording::format_version;
    meta["name"] = "evilrec";

    const std::string text = meta.dump(2);

    REQUIRE(mano::engine::platform::archive::write(
        archive, {{"manifest.json", to_bytes(text)},
                  {"../evil.txt", to_bytes("evil")}}));

    const std::string target = mano::tests::make_temp_dir();
    std::string imported;
    std::string error;

    REQUIRE_FALSE(import_archive(archive, target, imported, error));

    REQUIRE(error == localized(mano::engine::i18n::key::packageErrorFormat));
    REQUIRE(imported.empty());
    REQUIRE(directory_entries(target) == 0);

    REQUIRE_FALSE(mano::engine::platform::file::exists(target + "/evilrec"));

    REQUIRE_FALSE(mano::engine::platform::file::exists(target + "/evil.txt"));

    mano::tests::remove_temp_dir(workspace);
    mano::tests::remove_temp_dir(target);
}

TEST_CASE("recording package import rejects nested traversal entries",
          "[recording]") {
    const std::string workspace = mano::tests::make_temp_dir();
    const std::string archive = workspace + "/evil.manorecord";

    json meta;
    meta["format_version"] = mano::game::recording::format_version;
    meta["name"] = "evilrec";

    const std::string text = meta.dump(2);

    REQUIRE(mano::engine::platform::archive::write(
        archive, {{"manifest.json", to_bytes(text)},
                  {"assets/../../evil.txt", to_bytes("evil")}}));

    const std::string target = mano::tests::make_temp_dir();
    std::string imported;
    std::string error;

    REQUIRE_FALSE(import_archive(archive, target, imported, error));

    REQUIRE(error == localized(mano::engine::i18n::key::packageErrorFormat));
    REQUIRE(imported.empty());
    REQUIRE(directory_entries(target) == 0);

    mano::tests::remove_temp_dir(workspace);
    mano::tests::remove_temp_dir(target);
}

TEST_CASE("recording package import validates the manifest", "[recording]") {
    const std::string workspace = mano::tests::make_temp_dir();
    const std::string target = mano::tests::make_temp_dir();

    const std::string missing_manifest = workspace + "/missing.manorecord";

    REQUIRE(mano::engine::platform::archive::write(
        missing_manifest, {{"events.jsonl", to_bytes("{}\n")}}));

    std::string imported;
    std::string error;

    REQUIRE_FALSE(import_archive(missing_manifest, target, imported, error));

    REQUIRE(error == localized(mano::engine::i18n::key::packageErrorFormat));
    REQUIRE(directory_entries(target) == 0);

    const std::string wrong_version = workspace + "/wrong.manorecord";

    json meta;
    meta["format_version"] = mano::game::recording::format_version + 1;
    meta["name"] = "wrongrec";

    const std::string text = meta.dump(2);

    REQUIRE(mano::engine::platform::archive::write(
        wrong_version,
        {{"manifest.json", to_bytes(text)}, {"events.jsonl", to_bytes("")}}));

    REQUIRE_FALSE(import_archive(wrong_version, target, imported, error));

    REQUIRE(error == localized(mano::engine::i18n::key::packageErrorFormat));
    REQUIRE(directory_entries(target) == 0);

    const std::string invalid_name = workspace + "/invalid.manorecord";

    json unsafe;
    unsafe["format_version"] = mano::game::recording::format_version;
    unsafe["name"] = "../outside";

    const std::string unsafe_text = unsafe.dump(2);

    REQUIRE(mano::engine::platform::archive::write(
        invalid_name, {{"manifest.json", to_bytes(unsafe_text)}}));

    REQUIRE_FALSE(import_archive(invalid_name, target, imported, error));

    REQUIRE(error == localized(mano::engine::i18n::key::packageErrorFormat));
    REQUIRE(directory_entries(target) == 0);

    const std::string broken = workspace + "/broken.manorecord";

    write_text(broken, "this is not a zip archive");

    REQUIRE_FALSE(import_archive(broken, target, imported, error));

    REQUIRE(error == localized(mano::engine::i18n::key::packageErrorOpen));
    REQUIRE(imported.empty());

    mano::tests::remove_temp_dir(workspace);
    mano::tests::remove_temp_dir(target);
}
