#include "mano/engine/platform/file.h"

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <string>

#include "mano/tests/test_temp_dir.h"

namespace {

using mano::engine::platform::file::exists;
using mano::engine::platform::file::join;
using mano::engine::platform::file::make_dir;
using mano::engine::platform::file::native_path;
using mano::engine::platform::file::remove_tree;
using mano::engine::platform::file::write_text;

} // namespace

TEST_CASE("file remove tree deletes nested directories", "[file]") {
    const std::string directory = mano::tests::make_temp_dir();
    const std::string root = join(directory, "tree");
    const std::string deep_file = join(root, "branch/leaf/deep.txt");

    REQUIRE(make_dir(join(root, "branch/leaf")));
    REQUIRE(write_text(join(root, "top.txt"), "top"));
    REQUIRE(write_text(join(root, "branch/mid.txt"), "mid"));
    REQUIRE(write_text(deep_file, "deep"));
    REQUIRE(exists(deep_file));

    REQUIRE(remove_tree(root));
    REQUIRE_FALSE(exists(deep_file));
    REQUIRE_FALSE(exists(root));

    mano::tests::remove_temp_dir(directory);
}

TEST_CASE("native path resolves Chinese file names", "[file]") {
    const std::string directory = mano::tests::make_temp_dir();
    const std::string chinese_name = "中文目录";
    const std::string chinese_file = "中文文件.txt";
    const std::string path = join(directory, join(chinese_name, chinese_file));

    REQUIRE(make_dir(join(directory, chinese_name)));
    REQUIRE(write_text(path, "content"));

    const std::filesystem::path native = native_path(path);
    REQUIRE(std::filesystem::exists(native));
    REQUIRE(native.filename() == native_path(chinese_file));

    std::ifstream stream(native);
    std::string text;
    stream >> text;
    REQUIRE(text == "content");

    mano::tests::remove_temp_dir(directory);
}
