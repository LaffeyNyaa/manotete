#include <filesystem>
#include <fstream>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/platform/file.h"
#include "manotete/tests/test_temp_dir.h"

namespace {
using manotete::engine::platform::file::file_io;
using manotete::engine::platform::file::join;
} // namespace

TEST_CASE("file trees and native paths", "[file]") {
    const manotete::tests::temp_dir temp;
    const std::string &directory = temp.path();

    SECTION("remove tree deletes nested directories") {
        const auto root = join({.directory = directory, .name = "tree"});

        const auto deep_file =
            join({.directory = root, .name = "branch/leaf/deep.txt"});

        REQUIRE(file_io::make_dir(join({root, "branch/leaf"})));
        REQUIRE(file_io::write_text(join({root, "top.txt"}), "top"));
        REQUIRE(file_io::write_text(deep_file, "deep"));
        REQUIRE(file_io::remove_tree(root));
        REQUIRE_FALSE(file_io::exists(deep_file));
        REQUIRE_FALSE(file_io::exists(root));
    }

    SECTION("native path resolves Chinese file names") {
        const auto path = join({
            .directory = directory,
            .name = join({.directory = "中文目录", .name = "中文文件.txt"}),
        });

        REQUIRE(file_io::make_dir(join({directory, "中文目录"})));
        REQUIRE(file_io::write_text(path, "content"));
        const std::filesystem::path native = file_io::native_path(path);
        REQUIRE(std::filesystem::exists(native));
        REQUIRE(native.filename() == file_io::native_path("中文文件.txt"));
        std::ifstream stream(native);
        std::string text;
        stream >> text;
        REQUIRE(text == "content");
    }
}

TEST_CASE("UTF-8 paths survive Windows native conversions", "[file][utf8]") {
    SECTION("parent path keeps Chinese characters and mixed separators") {
        const std::string path =
            "C:\\Users\\Laffey\\AppData\\Roaming\\Manotete/scripts/啊啊啊/"
            "snapshot/map/scene_029.webp";

        REQUIRE(file_io::parent_path(path) ==
                "C:\\Users\\Laffey\\AppData\\Roaming\\Manotete/scripts/啊啊啊/"
                "snapshot/map");

        REQUIRE(file_io::parent_path(
                    "scripts/啊啊啊/snapshot/characters/橘雪莉/voice.mp3") ==
                "scripts/啊啊啊/snapshot/characters/橘雪莉");

        REQUIRE(file_io::parent_path("中文文件.txt").empty());
        REQUIRE(file_io::parent_path("/中文目录/中文文件.txt") == "/中文目录");
    }

    SECTION("native path round trips UTF-8 components") {
        const std::filesystem::path native =
            file_io::native_path("中文目录/橘雪莉/voice.mp3");

        REQUIRE(file_io::utf8_path(native.filename()) == "voice.mp3");

        REQUIRE(file_io::utf8_path(native.parent_path().filename()) ==
                "橘雪莉");

        REQUIRE(
            file_io::utf8_path(native.parent_path().parent_path().filename()) ==
            "中文目录");
    }

    SECTION("Chinese parent folders can be created and copied into") {
        const manotete::tests::temp_dir temp;

        const std::string source =
            join({.directory = temp.path(), .name = "源.txt"});

        REQUIRE(file_io::write_text(source, "你好"));

        const std::string target = join({
            .directory = temp.path(),
            .name = join(
                {.directory = "啊啊啊/snapshot/map", .name = "scene_029.webp"}),
        });

        REQUIRE(file_io::make_dir(file_io::parent_path(target)));

        REQUIRE(
            file_io::copy_stream({.source = source, .destination = target}));

        REQUIRE(file_io::read_text(target) == "你好");
    }
}
