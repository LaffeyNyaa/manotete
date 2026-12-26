#include <filesystem>
#include <fstream>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/platform/file.h"
#include "manotete/game/data/stale_temp_sweep.h"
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

TEST_CASE("stale staging sweep only reaches its own name shape",
          "[file][sweep]") {
    using manotete::game::data::stale_entry_rule;
    using manotete::game::data::stale_temp_sweep;

    const manotete::tests::temp_dir temp;

    const stale_entry_rule file_rule{
        .prefix = ".",
        .marker = ".tmp_",
        .suffix = "",
        .token_length = 16U,
        .head_token_length = 0U,
        .directory = false,
        .min_age_seconds = 0,
    };

    const auto staged = join({
        .directory = temp.path(),
        .name = ".settings.json.tmp_0123456789abcdef",
    });

    const auto real_file =
        join({.directory = temp.path(), .name = "settings.json"});

    const auto short_token =
        join({.directory = temp.path(), .name = ".settings.json.tmp_0123"});

    const auto wrong_token = join({
        .directory = temp.path(),
        .name = ".settings.json.tmp_0123456789abcdeZ",
    });

    const auto library_folder = join({
        .directory = temp.path(),
        .name = "characters",
    });

    const auto nested = join({
        .directory = library_folder,
        .name = ".aki.tmp_fedcba9876543210",
    });

    REQUIRE(file_io::make_dir(library_folder));

    for (const std::string &path : {
             staged,
             real_file,
             short_token,
             wrong_token,
             nested,
         }) {
        REQUIRE(file_io::write_text(path, "x"));
    }

    REQUIRE(stale_temp_sweep::sweep_tree(temp.path(), file_rule, 3U) == 2U);
    REQUIRE_FALSE(file_io::exists(staged));
    REQUIRE_FALSE(file_io::exists(nested));
    REQUIRE(file_io::exists(real_file));
    REQUIRE(file_io::exists(short_token));
    REQUIRE(file_io::exists(wrong_token));

    const stale_entry_rule dir_rule{
        .prefix = ".manotete_room_scripts_",
        .marker = "",
        .suffix = "",
        .token_length = 16U,
        .head_token_length = 0U,
        .directory = true,
        .min_age_seconds = 0,
    };

    const auto snapshot = join({
        .directory = temp.path(),
        .name = ".manotete_room_scripts_0123456789abcdef",
    });

    const auto lookalike = join({
        .directory = temp.path(),
        .name = ".manotete_room_scripts_notes",
    });

    REQUIRE(file_io::make_dir(join({.directory = snapshot, .name = "1"})));

    REQUIRE(file_io::write_text(
        join({.directory = snapshot, .name = "1/x.json"}), "{}"));

    REQUIRE(file_io::make_dir(lookalike));

    REQUIRE(stale_temp_sweep::sweep(temp.path(), dir_rule) == 1U);
    REQUIRE_FALSE(file_io::exists(snapshot));
    REQUIRE(file_io::is_directory(lookalike));

    REQUIRE(stale_temp_sweep::sweep(temp.path(), file_rule) == 0U);
}
