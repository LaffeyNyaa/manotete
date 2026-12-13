#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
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
namespace archive = manotete::engine::platform::archive;
namespace file = manotete::engine::platform::file;
namespace keys = manotete::engine::i18n::key;
namespace recording = manotete::game::recording;
using file::join;
using manotete::tests::localized;
using manotete::tests::sample_manifest;
using manotete::tests::temp_dir;
using manotete::tests::to_bytes;
using manotete::tests::write_binary;
using manotete::tests::write_file;
using recording::export_archive;
using recording::import_archive;
using recording::write_manifest;

std::vector<std::uint8_t> manifest_entry(const std::string &name) {
    nlohmann::json meta;
    meta.update({{"format_version", recording::format_version}});
    meta.update({{"name", name}});
    return to_bytes(meta.dump());
}

std::vector<std::string> tree_of(const std::string &root) {
    std::vector<std::string> names;
    const fs::path base = file::native_path(root);

    for (const fs::directory_entry &entry :
         fs::recursive_directory_iterator(base)) {
        if (entry.is_regular_file()) {
            names.push_back(
                entry.path().lexically_relative(base).generic_string());
        }
    }

    std::ranges::sort(names);
    return names;
}
} // namespace

TEST_CASE("recording package round trips and rejects damage", "[recording]") {
    const temp_dir workspace;
    const temp_dir target;
    const std::string &base = workspace.path();
    std::string imported;
    std::string error;

    SECTION("a recording package round trips its files") {
        const std::string directory = join(base, "session");
        const std::string package = join(base, "session.manoteterecord");
        REQUIRE(write_manifest(directory, sample_manifest(), error));
        write_file(join(directory, "map.json"), R"({"id":"map_001"})");
        write_file(join(directory, "events.jsonl"), "{\"t\":1}\n");
        write_binary(join(directory, "assets/image.webp"), to_bytes("image"));
        const std::vector<std::string> expected = tree_of(directory);
        REQUIRE(export_archive(directory, package, error));
        REQUIRE(file::size(package).value_or(0) > 0);
        REQUIRE(import_archive(package, target.path(), imported, error));
        REQUIRE(tree_of(imported) == expected);
        std::string second;
        REQUIRE(import_archive(package, target.path(), second, error));
        REQUIRE(second == join(target.path(), "session (2)"));
    }

    SECTION("a recording package import rejects damaged archives") {
        const std::string &root = target.path();
        const std::string traversal = join(base, "traversal.manoteterecord");

        REQUIRE(archive::write(traversal,
                               {{"manifest.json", manifest_entry("evil")},
                                {"../evil.txt", to_bytes("evil")}}));

        REQUIRE_FALSE(import_archive(traversal, root, imported, error));
        REQUIRE(error == localized(keys::packageErrorFormat));
        const std::string duplicate = join(base, "duplicate.manoteterecord");

        REQUIRE(
            archive::write(duplicate, {{"manifest.json", manifest_entry("dup")},
                                       {"events.jsonl", to_bytes("{}\n")},
                                       {"Events.jsonl", to_bytes("{}\n")}}));

        REQUIRE_FALSE(import_archive(duplicate, root, imported, error));
        REQUIRE(error == localized(keys::packageErrorFormat));
        const std::string nameless = join(base, "nameless.manoteterecord");
        REQUIRE(archive::write(nameless, {{"events.jsonl", to_bytes("{}\n")}}));
        REQUIRE_FALSE(import_archive(nameless, root, imported, error));
        REQUIRE(error == localized(keys::packageErrorFormat));
        const std::string broken = join(base, "broken.manoteterecord");
        write_file(broken, "not a zip");
        REQUIRE_FALSE(import_archive(broken, root, imported, error));
        REQUIRE(error == localized(keys::packageErrorOpen));
        REQUIRE(imported.empty());
        REQUIRE_FALSE(export_archive(join(base, "nowhere"), broken, error));
        REQUIRE(error == localized(keys::packageErrorOpen));
    }
}
