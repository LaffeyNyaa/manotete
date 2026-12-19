#include <filesystem>
#include <fstream>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/platform/file.h"
#include "manotete/tests/test_temp_dir.h"

namespace {
using manotete::engine::platform::file::exists;
using manotete::engine::platform::file::join;
using manotete::engine::platform::file::make_dir;
using manotete::engine::platform::file::native_path;
using manotete::engine::platform::file::remove_tree;
using manotete::engine::platform::file::write_text;
} // namespace

TEST_CASE("file trees and native paths", "[file]") {
    const std::string directory = manotete::tests::make_temp_dir();

    SECTION("remove tree deletes nested directories") {
        const auto root = join({.directory = directory, .name = "tree"});

        const auto deep_file =
            join({.directory = root, .name = "branch/leaf/deep.txt"});

        REQUIRE(make_dir(join({root, "branch/leaf"})));
        REQUIRE(write_text(join({root, "top.txt"}), "top"));
        REQUIRE(write_text(deep_file, "deep"));
        REQUIRE(remove_tree(root));
        REQUIRE_FALSE(exists(deep_file));
        REQUIRE_FALSE(exists(root));
    }

    SECTION("native path resolves Chinese file names") {
        const auto path = join({
            .directory = directory,
            .name = join({.directory = "中文目录", .name = "中文文件.txt"}),
        });

        REQUIRE(make_dir(join({directory, "中文目录"})));
        REQUIRE(write_text(path, "content"));
        const std::filesystem::path native = native_path(path);
        REQUIRE(std::filesystem::exists(native));
        REQUIRE(native.filename() == native_path("中文文件.txt"));
        std::ifstream stream(native);
        std::string text;
        stream >> text;
        REQUIRE(text == "content");
    }

    manotete::tests::remove_temp_dir(directory);
}
