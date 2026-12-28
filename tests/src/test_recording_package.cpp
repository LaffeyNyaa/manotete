#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <ranges>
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
using recording::package_ops;

using recording::import_result;
using recording::manifest_io;

std::vector<std::uint8_t> manifest_entry(const std::string &name) {
    nlohmann::json meta;
    meta.update({{"format_version", recording::format_version}});
    meta.update({{"name", name}});
    return to_bytes(meta.dump());
}

class package_tree_fixture {
  public:
    static std::vector<std::string> tree_of(const std::string &root) {
        std::vector<std::string> names;
        const fs::path base = file::file_io::native_path(root);

        for (const fs::directory_entry &entry :
             fs::recursive_directory_iterator(base)) {
            if (entry.is_regular_file()) {
                names.push_back(file::file_io::generic_utf8_path(
                    entry.path().lexically_relative(base)));
            }
        }

        std::ranges::sort(names);
        return names;
    }
};
} // namespace

TEST_CASE("recording package round trips and rejects damage", "[recording]") {
    const temp_dir workspace;
    const temp_dir target;
    const std::string &base = workspace.path();
    std::string error;
    import_result outcome;

    SECTION("a recording package round trips its files") {
        const std::string directory =
            join({.directory = base, .name = "session"});

        const std::string package =
            join({.directory = base, .name = "session.manoteterecord"});

        REQUIRE(
            manifest_io::write_manifest(directory, sample_manifest(), error));

        write_file(join({.directory = directory, .name = "map.json"}),
                   R"({"id":"map_001"})");

        write_file(join({.directory = directory, .name = "events.jsonl"}),
                   "{\"t\":1}\n");

        write_binary(
            join({.directory = directory, .name = "assets/image.webp"}),
            to_bytes("image"));

        const std::vector<std::string> expected =
            package_tree_fixture::tree_of(directory);

        REQUIRE(package_ops::export_archive(
            {.directory = directory, .output = package}, error));

        REQUIRE(file::file_io::size(package).value_or(0) > 0);

        REQUIRE(package_ops::import_archive(
            {.source = package, .root = target.path()}, outcome));

        REQUIRE(package_tree_fixture::tree_of(outcome.imported_directory) ==
                expected);

        import_result second;

        REQUIRE(package_ops::import_archive(
            {.source = package, .root = target.path()}, second));

        REQUIRE(second.imported_directory ==
                join({target.path(), "session (2)"}));
    }

    SECTION("a recording package import rejects damaged archives") {
        const std::string &root = target.path();

        struct damaged_archive {
            std::string name;
            std::vector<archive::entry> entries;
        };

        const std::vector<damaged_archive> damaged{
            {
                .name = "traversal",
                .entries =
                    {
                        {
                            .name = "manifest.json",
                            .bytes = manifest_entry("evil"),
                        },
                        {.name = "../evil.txt", .bytes = to_bytes("evil")},
                    },
            },
            {
                .name = "duplicate",
                .entries =
                    {
                        {
                            .name = "manifest.json",
                            .bytes = manifest_entry("dup"),
                        },
                        {.name = "events.jsonl", .bytes = to_bytes("{}\n")},
                        {.name = "Events.jsonl", .bytes = to_bytes("{}\n")},
                    },
            },
            {
                .name = "nameless",
                .entries =
                    {
                        {.name = "events.jsonl", .bytes = to_bytes("{}\n")},
                    },
            },
        };

        for (const damaged_archive &item : damaged) {
            const std::string path = join(
                {.directory = base, .name = item.name + ".manoteterecord"});

            REQUIRE(archive::archive_io::write(path, item.entries));

            REQUIRE_FALSE(package_ops::import_archive(
                {.source = path, .root = root}, outcome));

            REQUIRE(outcome.error == localized(keys::packageErrorFormat));
        }

        const std::string broken =
            join({.directory = base, .name = "broken.manoteterecord"});

        write_file(broken, "not a zip");

        REQUIRE_FALSE(package_ops::import_archive(
            {.source = broken, .root = root}, outcome));

        REQUIRE(outcome.error == localized(keys::packageErrorOpen));
        REQUIRE(outcome.imported_directory.empty());

        REQUIRE_FALSE(package_ops::export_archive(
            {.directory = join({base, "nowhere"}), .output = broken}, error));

        REQUIRE(error == localized(keys::packageErrorOpen));
    }
}
