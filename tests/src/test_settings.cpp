#include <string>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/core/settings.h"
#include "manotete/engine/online/dashscope.h"
#include "manotete/engine/online/fishaudio.h"
#include "manotete/tests/test_files.h"
#include "manotete/tests/test_temp_dir.h"

namespace {

namespace online = manotete::engine::online;

using manotete::engine::core::load;
using manotete::engine::core::save;
using manotete::engine::core::settings;
using manotete::tests::write_file;
using online::dashscope_mt_model_id;
using online::dashscope_provider_id;
using online::dashscope_tts_alt_model_id;
using online::dashscope_tts_model_id;

std::string settings_path(const manotete::tests::temp_dir &temp) {
    return temp.path() + "/settings.json";
}

} // namespace

TEST_CASE("settings defaults", "[settings]") {
    const settings defaults = manotete::engine::core::defaults();
    REQUIRE(defaults.display_mode == 1);
    REQUIRE(defaults.music_volume == 0.05f);
    REQUIRE(defaults.voice_volume == 1.0f);
    REQUIRE_FALSE(defaults.show_fps);
    REQUIRE_FALSE(defaults.nickname.empty());
    REQUIRE(defaults.lobby_capacity == 13);
    REQUIRE(defaults.lobby_port == 13131);
    REQUIRE(defaults.lobby_servers.empty());
    REQUIRE_FALSE(defaults.voice_synthesis);
    REQUIRE_FALSE(defaults.voice_translation);
    REQUIRE_FALSE(defaults.online_tts);
    REQUIRE_FALSE(defaults.online_mt);
    REQUIRE(defaults.online_tts_provider == dashscope_provider_id);
    REQUIRE(defaults.online_tts_model == dashscope_tts_model_id);
    REQUIRE(defaults.online_mt_provider == dashscope_provider_id);
    REQUIRE(defaults.online_mt_model == dashscope_mt_model_id);
    REQUIRE_FALSE(defaults.bots);
    REQUIRE(defaults.bots_provider == dashscope_provider_id);
    REQUIRE(defaults.bots_model == "qwen3.8-flash");
    REQUIRE(defaults.bots_key.empty());
}

TEST_CASE("fish settings keep their provider and default model", "[settings]") {
    const manotete::tests::temp_dir temp;
    const std::string path = settings_path(temp);

    write_file(path,
               R"({"online_tts_provider":"fish-audio","online_tts_model":""})");

    settings loaded;
    REQUIRE(load(loaded, path));
    REQUIRE(loaded.online_tts_provider == online::fishaudio_provider_id);
    REQUIRE(loaded.online_tts_model == online::fishaudio_tts_model_id);

    loaded.online_tts_key = "fish-test-key";
    REQUIRE(save(loaded, path));

    settings restored;
    REQUIRE(load(restored, path));
    REQUIRE(restored.online_tts_key == "fish-test-key");
}

TEST_CASE("settings save and load roundtrip", "[settings]") {
    const manotete::tests::temp_dir temp;
    const std::string path = settings_path(temp);

    settings saved;
    saved.display_mode = 0;
    saved.music_volume = 0.5f;
    saved.voice_volume = 0.25f;
    saved.nickname = "小雪";
    saved.show_fps = true;
    saved.language = "en";
    saved.voice_synthesis = true;
    saved.voice_translation = true;
    saved.lobby_room_name = "测试房间";
    saved.lobby_capacity = 7;
    saved.lobby_admin_password = "secret";
    saved.lobby_port = 23456;
    saved.lobby_character_id = "char_001";
    saved.online_tts = true;
    saved.online_mt = false;
    saved.online_tts_provider = "dashscope-cn-beijing";
    saved.online_tts_model = "qwen-audio-3.1-tts-plus";
    saved.online_tts_key = "sk-tts";
    saved.online_mt_provider = "dashscope-cn-beijing";
    saved.online_mt_model = "qwen-mt-plus";
    saved.online_mt_key = "sk-mt";
    saved.bots = true;
    saved.bots_provider = "tokenhub-cn-guangzhou";
    saved.bots_model = "hy4";
    saved.bots_key = "sk-bots";

    saved.lobby_servers = {{"127.0.0.1:13131", "Room"},
                           {"example.com:13131", ""}};

    REQUIRE(save(saved, path));

    settings loaded;
    loaded.language = "zh";
    REQUIRE(load(loaded, path));
    REQUIRE(loaded.display_mode == 0);
    REQUIRE(loaded.music_volume == 0.5f);
    REQUIRE(loaded.voice_volume == 0.25f);
    REQUIRE(loaded.nickname == "小雪");
    REQUIRE(loaded.show_fps);
    REQUIRE(loaded.language == "en");
    REQUIRE(loaded.voice_synthesis);
    REQUIRE(loaded.voice_translation);
    REQUIRE(loaded.lobby_room_name == "测试房间");
    REQUIRE(loaded.lobby_capacity == 7);
    REQUIRE(loaded.lobby_admin_password == "secret");
    REQUIRE(loaded.lobby_port == 23456);
    REQUIRE(loaded.lobby_character_id == "char_001");
    REQUIRE(loaded.online_tts);
    REQUIRE_FALSE(loaded.online_mt);
    REQUIRE(loaded.online_tts_provider == "dashscope-cn-beijing");
    REQUIRE(loaded.online_tts_model == "qwen-audio-3.1-tts-plus");
    REQUIRE(loaded.online_tts_key == "sk-tts");
    REQUIRE(loaded.online_mt_provider == "dashscope-cn-beijing");
    REQUIRE(loaded.online_mt_model == "qwen-mt-plus");
    REQUIRE(loaded.online_mt_key == "sk-mt");
    REQUIRE(loaded.bots);
    REQUIRE(loaded.bots_provider == "tokenhub-cn-guangzhou");
    REQUIRE(loaded.bots_model == "hy4");
    REQUIRE(loaded.bots_key == "sk-bots");
    REQUIRE(loaded.lobby_servers.size() == 2);
    REQUIRE(loaded.lobby_servers[0].address == "127.0.0.1:13131");
    REQUIRE(loaded.lobby_servers[0].name == "Room");
    REQUIRE(loaded.lobby_servers[1].address == "example.com:13131");
    REQUIRE(loaded.lobby_servers[1].name.empty());
}

TEST_CASE("settings load keeps unlisted fields", "[settings]") {
    const manotete::tests::temp_dir temp;
    const std::string path = settings_path(temp);
    write_file(path, "{\"lobby_port\": 4321}");

    settings loaded;
    loaded.display_mode = 1;
    loaded.music_volume = 0.5f;
    loaded.nickname = "keep";
    loaded.lobby_port = 13131;
    REQUIRE(load(loaded, path));
    REQUIRE(loaded.lobby_port == 4321);
    REQUIRE(loaded.display_mode == 1);
    REQUIRE(loaded.music_volume == 0.5f);
    REQUIRE(loaded.nickname == "keep");
}

TEST_CASE("settings load online fields", "[settings]") {
    const manotete::tests::temp_dir temp;
    const std::string path = settings_path(temp);

    write_file(path, "{\"online_tts\": true,"
                     " \"online_mt\": true,"
                     " \"online_tts_provider\": \"dashscope-cn-beijing\","
                     " \"online_tts_model\": \"" +
                         std::string{dashscope_tts_alt_model_id} +

                         "\","
                         " \"online_tts_key\": \"sk-tts\","
                         " \"online_mt_provider\": \"dashscope-cn-beijing\","
                         " \"online_mt_model\": \"qwen-mt-plus\","
                         " \"online_mt_key\": \"sk-mt\"}");

    settings loaded;
    REQUIRE(load(loaded, path));
    REQUIRE(loaded.online_tts);
    REQUIRE(loaded.online_mt);
    REQUIRE(loaded.online_tts_provider == dashscope_provider_id);
    REQUIRE(loaded.online_tts_model == dashscope_tts_alt_model_id);
    REQUIRE(loaded.online_tts_key == "sk-tts");
    REQUIRE(loaded.online_mt_provider == dashscope_provider_id);
    REQUIRE(loaded.online_mt_model == dashscope_mt_model_id);
    REQUIRE(loaded.online_mt_key == "sk-mt");

    SECTION("wrong json types are ignored") {
        write_file(path, "{\"online_tts\": 1, \"online_mt\": \"yes\","
                         " \"online_tts_key\": 42}");

        settings reloaded;
        reloaded.online_tts = true;
        reloaded.online_mt = true;
        reloaded.online_tts_key = "keep";
        REQUIRE(load(reloaded, path));
        REQUIRE(reloaded.online_tts);
        REQUIRE(reloaded.online_mt);
        REQUIRE(reloaded.online_tts_key == "keep");
    }

    SECTION("empty fields fall back to the defaults") {
        write_file(path, "{\"online_tts\": true,"
                         " \"online_tts_provider\": \"\","
                         " \"online_tts_model\": \"\","
                         " \"online_mt_provider\": \"\","
                         " \"online_mt_model\": \"\"}");

        settings reloaded;
        REQUIRE(load(reloaded, path));
        REQUIRE(reloaded.online_tts);
        REQUIRE_FALSE(reloaded.online_mt);
        REQUIRE(reloaded.online_tts_provider == dashscope_provider_id);
        REQUIRE(reloaded.online_tts_model == dashscope_tts_model_id);
        REQUIRE(reloaded.online_mt_provider == dashscope_provider_id);
        REQUIRE(reloaded.online_mt_model == dashscope_mt_model_id);
    }

    SECTION("absent fields load as the defaults") {
        write_file(path, "{\"online_mt\": true}");

        settings reloaded;
        REQUIRE(load(reloaded, path));
        REQUIRE_FALSE(reloaded.online_tts);
        REQUIRE(reloaded.online_mt);
        REQUIRE(reloaded.online_tts_provider == dashscope_provider_id);
        REQUIRE(reloaded.online_tts_model == dashscope_tts_model_id);
        REQUIRE(reloaded.online_mt_provider == dashscope_provider_id);
        REQUIRE(reloaded.online_mt_model == dashscope_mt_model_id);
    }

    SECTION("a stored model survives an absent field") {
        write_file(path, "{\"online_tts\": true}");

        settings reloaded;
        reloaded.online_tts_model = std::string(dashscope_tts_alt_model_id);
        REQUIRE(load(reloaded, path));
        REQUIRE(reloaded.online_tts_model == dashscope_tts_alt_model_id);
    }
}

TEST_CASE("settings load bots fields", "[settings]") {
    const manotete::tests::temp_dir temp;
    const std::string path = settings_path(temp);

    write_file(path, "{\"bots\": true,"
                     " \"bots_provider\": \"deepseek\","
                     " \"bots_model\": \"deepseek-flash\","
                     " \"bots_key\": \"sk-chat\"}");

    settings loaded;
    REQUIRE(load(loaded, path));
    REQUIRE(loaded.bots);
    REQUIRE(loaded.bots_provider == "deepseek");
    REQUIRE(loaded.bots_model == "deepseek-flash");
    REQUIRE(loaded.bots_key == "sk-chat");

    SECTION("wrong json types are ignored") {
        write_file(path, "{\"bots\": 1, \"bots_provider\": 42,"
                         " \"bots_model\": [], \"bots_key\": true}");

        settings reloaded;
        reloaded.bots = true;
        reloaded.bots_provider = "keep";
        reloaded.bots_model = "keep";
        reloaded.bots_key = "keep";
        REQUIRE(load(reloaded, path));
        REQUIRE(reloaded.bots);
        REQUIRE(reloaded.bots_provider == "keep");
        REQUIRE(reloaded.bots_model == "keep");
        REQUIRE(reloaded.bots_key == "keep");
    }

    SECTION("absent fields load as the defaults") {
        write_file(path, "{}");

        settings reloaded;
        REQUIRE(load(reloaded, path));
        REQUIRE_FALSE(reloaded.bots);
        REQUIRE(reloaded.bots_provider == dashscope_provider_id);
        REQUIRE(reloaded.bots_model == "qwen3.8-flash");
        REQUIRE(reloaded.bots_key.empty());
    }

    SECTION("a stored model survives an absent provider") {
        write_file(path, "{\"bots\": true}");

        settings reloaded;
        reloaded.bots_model = "hy4";
        REQUIRE(load(reloaded, path));
        REQUIRE(reloaded.bots_model == "hy4");
    }

    SECTION("an empty model falls back to the provider's first chat model") {
        write_file(path, "{\"bots\": true,"
                         " \"bots_provider\": \"tokenhub-cn-guangzhou\","
                         " \"bots_model\": \"\"}");

        settings reloaded;
        REQUIRE(load(reloaded, path));
        REQUIRE(reloaded.bots_model == "hy4-flash");
    }
}

TEST_CASE("settings save lobby servers in insertion order", "[settings]") {
    const manotete::tests::temp_dir temp;
    const std::string path = settings_path(temp);

    settings saved;

    saved.lobby_servers = {
        {"b.example:2", "Second"}, {"a.example:1", ""}, {"", "NoAddress"}};

    REQUIRE(save(saved, path));

    settings loaded;
    REQUIRE(load(loaded, path));
    REQUIRE(loaded.lobby_servers.size() == 2);
    REQUIRE(loaded.lobby_servers[0].address == "b.example:2");
    REQUIRE(loaded.lobby_servers[0].name == "Second");
    REQUIRE(loaded.lobby_servers[1].address == "a.example:1");
    REQUIRE(loaded.lobby_servers[1].name.empty());
}

TEST_CASE("settings load malformed lobby servers", "[settings]") {
    const manotete::tests::temp_dir temp;
    const std::string path = settings_path(temp);

    write_file(path, "{\"lobby_port\": 4321,"
                     " \"lobby_servers\": ["
                     "  {\"name\": \"NoAddr\"},"
                     "  {\"address\": 5},"
                     "  {\"address\": \"ok:1\", \"name\": 7},"
                     "  \"not an object\","
                     "  {\"address\": \"\", \"name\": \"Empty\"},"
                     "  {\"address\": \"ok:2\"}]}");

    settings loaded;
    REQUIRE(load(loaded, path));
    REQUIRE(loaded.lobby_port == 4321);
    REQUIRE(loaded.lobby_servers.size() == 2);
    REQUIRE(loaded.lobby_servers[0].address == "ok:1");
    REQUIRE(loaded.lobby_servers[0].name.empty());
    REQUIRE(loaded.lobby_servers[1].address == "ok:2");
    REQUIRE(loaded.lobby_servers[1].name.empty());

    SECTION("a non-array value leaves the list empty") {
        write_file(path, "{\"lobby_servers\": 5, \"lobby_port\": 4321}");

        settings reloaded;
        reloaded.lobby_servers = {{"keep:1", "Keep"}};
        REQUIRE(load(reloaded, path));
        REQUIRE(reloaded.lobby_port == 4321);
        REQUIRE(reloaded.lobby_servers.empty());
    }

    SECTION("a missing key keeps the stored list") {
        write_file(path, "{}");

        settings reloaded;
        reloaded.lobby_servers = {{"keep:1", "Keep"}};
        REQUIRE(load(reloaded, path));
        REQUIRE(reloaded.lobby_servers.size() == 1);
        REQUIRE(reloaded.lobby_servers[0].address == "keep:1");
        REQUIRE(reloaded.lobby_servers[0].name == "Keep");
    }
}

TEST_CASE("settings load caps the lobby server list", "[settings]") {
    const manotete::tests::temp_dir temp;
    const std::string path = settings_path(temp);

    std::string payload = "{\"lobby_servers\":[";

    for (std::size_t index = 0;
         index < manotete::engine::core::lobby_server_limit + 3; ++index) {
        if (index > 0) {
            payload += ",";
        }

        payload += "{\"address\":\"host" + std::to_string(index) + ":1\"}";
    }

    payload += "]}";
    write_file(path, payload);

    settings loaded;
    REQUIRE(load(loaded, path));

    REQUIRE(loaded.lobby_servers.size() ==
            manotete::engine::core::lobby_server_limit);

    REQUIRE(loaded.lobby_servers.back().address == "host63:1");
}

TEST_CASE("settings load rejects malformed json and missing files",
          "[settings]") {
    const manotete::tests::temp_dir temp;
    const std::string path = settings_path(temp);
    write_file(path, "not json at all");

    settings loaded;
    loaded.display_mode = 1;
    loaded.nickname = "keep";
    REQUIRE_FALSE(load(loaded, path));
    REQUIRE(loaded.display_mode == 1);
    REQUIRE(loaded.nickname == "keep");

    SECTION("wrong json types are ignored") {
        write_file(path,
                   "{\"display_mode\": \"fullscreen\", \"lobby_port\": true}");

        REQUIRE(load(loaded, path));
        REQUIRE(loaded.display_mode == 1);
        REQUIRE(loaded.lobby_port == 13131);
    }

    SECTION("missing file fails") {
        REQUIRE_FALSE(load(loaded, temp.path() + "/missing/settings.json"));
    }
}
