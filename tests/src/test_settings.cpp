#include <cstddef>
#include <filesystem>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/online/dashscope.h"
#include "manotete/engine/online/fishaudio.h"
#include "manotete/engine/online/tokenhub_client.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/core/settings.h"
#include "manotete/tests/test_files.h"
#include "manotete/tests/test_temp_dir.h"

namespace {
namespace online = manotete::engine::online;
namespace tests = manotete::tests;
using manotete::game::core::lobby_server_limit;
using manotete::game::core::settings_io;

using manotete::game::core::settings;
} // namespace

TEST_CASE("settings persist and fall back to their defaults", "[settings]") {
    const tests::temp_dir temp;
    const auto path = temp.path() + "/settings.json";
    settings loaded;

    SECTION("defaults come from the default providers") {
        const auto defaults = manotete::game::core::defaults();
        REQUIRE(defaults.online_tts_provider == online::dashscope_provider_id);
        REQUIRE(defaults.online_tts_model == online::dashscope_tts_model_id);
        REQUIRE(defaults.bots_model == "qwen3.8-flash");
    }

    SECTION("save and load keep the stored values") {
        settings saved;
        saved.nickname = "小雪";
        saved.language = "en";
        saved.lobby_port = 23456;

        saved.lobby_servers = {
            {.address = "b.example:2", .name = "Second"},
            {.address = "", .name = "NoAddress"},
            {.address = "a.example:1", .name = ""},
        };

        REQUIRE(settings_io::save(saved, path));

        REQUIRE(settings_io::load(loaded, path));
        REQUIRE(loaded.nickname == "小雪");
        REQUIRE(loaded.language == "en");
        REQUIRE(loaded.lobby_port == 23456);
        REQUIRE(loaded.lobby_servers.size() == 2);
        REQUIRE(loaded.lobby_servers.at(0).address == "b.example:2");
        REQUIRE(loaded.lobby_servers.at(1).address == "a.example:1");
    }

    SECTION("unlisted fields keep their values and bad types are ignored") {
        tests::write_file(path, "{\"lobby_port\": 4321}");
        loaded.nickname = "keep";
        loaded.lobby_port = 13131;
        REQUIRE(settings_io::load(loaded, path));
        REQUIRE(loaded.lobby_port == 4321);
        REQUIRE(loaded.nickname == "keep");
        tests::write_file(path, "not json at all");
        REQUIRE_FALSE(settings_io::load(loaded, path));
        REQUIRE(loaded.lobby_port == 4321);

        REQUIRE_FALSE(
            settings_io::load(loaded, temp.path() + "/missing/settings.json"));

        tests::write_file(path, "{\"display_mode\": \"fullscreen\","
                                " \"lobby_port\": true,"
                                " \"voice_synthesis\": 1}");

        REQUIRE(settings_io::load(loaded, path));
        REQUIRE(loaded.lobby_port == 4321);
        REQUIRE_FALSE(loaded.voice_synthesis);
    }

    SECTION("an empty provider or model falls back to its default") {
        tests::write_file(
            path,
            R"({"online_tts_provider":"fish-audio","online_tts_model":""})");

        REQUIRE(settings_io::load(loaded, path));
        REQUIRE(loaded.online_tts_provider == online::fishaudio_provider_id);
        REQUIRE(loaded.online_tts_model == online::fishaudio_tts_model_id);

        tests::write_file(path, R"({"bots_provider":"tokenhub-cn-guangzhou"})");

        settings bots;
        REQUIRE(settings_io::load(bots, path));
        REQUIRE(bots.bots_model == "hy4-flash");
    }

    SECTION("TokenHub chat models persist and default to hy4-flash") {
        tests::write_file(path, R"({"bots_provider":"tokenhub-cn-guangzhou",)"
                                R"("bots_model":"deepseek/deepseek-flash"})");

        settings bots;
        REQUIRE(settings_io::load(bots, path));
        REQUIRE(bots.bots_provider == online::tokenhub_provider_id);
        REQUIRE(bots.bots_model == "deepseek/deepseek-flash");

        REQUIRE(settings_io::save(bots, path));

        settings reloaded;
        REQUIRE(settings_io::load(reloaded, path));
        REQUIRE(reloaded.bots_model == "deepseek/deepseek-flash");
    }

    SECTION("malformed lobby servers are dropped and the list is capped") {
        tests::write_file(path, "{\"lobby_servers\":[{\"name\":\"NoAddr\"},"
                                "{\"address\":5},{\"address\":\"ok:1\","
                                "\"name\":7},\"not an object\","
                                "{\"address\":\"\"},{\"address\":\"ok:2\"}]}");

        REQUIRE(settings_io::load(loaded, path));
        REQUIRE(loaded.lobby_servers.size() == 2);
        REQUIRE(loaded.lobby_servers.at(0).address == "ok:1");
        REQUIRE(loaded.lobby_servers.at(1).address == "ok:2");

        std::string payload;

        for (std::size_t index = 0; index < lobby_server_limit + 3; ++index) {
            payload +=
                (index == 0 ? "" : ",") +
                (R"({"address":"host)" + std::to_string(index) + ":1\"}");
        }

        tests::write_file(path, "{\"lobby_servers\":[" + payload + "]}");

        settings capped;
        REQUIRE(settings_io::load(capped, path));
        REQUIRE(capped.lobby_servers.size() == lobby_server_limit);

        REQUIRE(capped.lobby_servers.back().address ==
                "host" + std::to_string(lobby_server_limit - 1) + ":1");
    }
}

#ifndef _WIN32
TEST_CASE("a saved settings file is narrowed to its owner", "[settings]") {
    const tests::temp_dir temp;
    const std::string path = temp.path() + "/settings.json";

    settings source;
    source.online_tts_key = "secret";
    REQUIRE(settings_io::save(source, path));

    std::error_code error;

    const std::filesystem::perms mode =
        std::filesystem::status(
            manotete::engine::platform::file::file_io::native_path(path), error)
            .permissions();

    REQUIRE_FALSE(error);

    REQUIRE((mode & std::filesystem::perms::group_all) ==
            std::filesystem::perms::none);

    REQUIRE((mode & std::filesystem::perms::others_all) ==
            std::filesystem::perms::none);
}
#endif
