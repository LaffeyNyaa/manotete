#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/recording/capture_journal.h"
#include "manotete/game/recording/definition.h"
#include "manotete/game/recording/event.h"
#include "manotete/game/recording/journal.h"
#include "manotete/game/recording/manifest.h"
#include "manotete/game/recording/paths.h"
#include "manotete/tests/test_files.h"
#include "manotete/tests/test_i18n.h"
#include "manotete/tests/test_recording.h"
#include "manotete/tests/test_temp_dir.h"

namespace {

namespace fs = std::filesystem;
namespace file = manotete::engine::platform::file;
using json = nlohmann::ordered_json;
using manotete::game::net::id_capacity;
using manotete::game::net::max_players;
using manotete::game::net::name_capacity;
using manotete::game::net::protocol_version;
using manotete::game::net::wire_copy;
using manotete::game::net::wire_text;
using manotete::game::play::expression;
using manotete::game::recording::append_character_definition;
using manotete::game::recording::append_events;
using manotete::game::recording::character_definition;
using manotete::game::recording::chat_event;
using manotete::game::recording::decode_event;
using manotete::game::recording::encode_event;
using manotete::game::recording::event;
using manotete::game::recording::event_kind;
using manotete::game::recording::format_version;
using manotete::game::recording::manifest;
using manotete::game::recording::map_definition;
using manotete::game::recording::music_definition;
using manotete::game::recording::read_character_definitions;
using manotete::game::recording::read_events;
using manotete::game::recording::read_manifest;
using manotete::game::recording::read_map_definition;
using manotete::game::recording::recording_name;
using manotete::game::recording::recordings_root;
using manotete::game::recording::scene_definition;
using manotete::game::recording::unique_recording_name;
using manotete::game::recording::voice_event;
using manotete::game::recording::voice_status_event;
using manotete::game::recording::write_manifest;
using manotete::game::recording::write_map_definition;
using manotete::game::recording::recorder_detail::capture_journal;
using manotete::game::recording::recorder_detail::journal_setup;
using manotete::tests::ensure_parent;
using manotete::tests::localized;
using manotete::tests::sample_manifest;
using manotete::tests::temp_dir;
using manotete::tests::write_file;

void append_text(const std::string &path, std::string_view text) {
    ensure_parent(path);

    std::ofstream stream(file::native_path(path),
                         std::ios::binary | std::ios::app);

    REQUIRE(stream.is_open());
    stream << text;
    stream.flush();
    REQUIRE(static_cast<bool>(stream));
}

bool digit_at(const std::string &text, std::size_t index) {
    return index < text.size() && text[index] >= '0' && text[index] <= '9';
}

event sample_room_event() {
    event value;
    value.time_ms = 1234;
    value.kind = event_kind::Room;
    auto &state = value.room.state;
    wire_copy(state.room_name, name_capacity, "room one");
    wire_copy(state.map_id, id_capacity, "map_001");
    wire_copy(state.map_name, name_capacity, "Sunset Hall");
    state.capacity = 8;
    state.count = 2;
    state.voice_synthesis = 1;
    state.voice_translation = 1;
    state.voice_online = 1;
    state.mt_online = 0;
    manotete::game::net::message_player &alice = state.players[0];
    alice.id = 1;
    alice.resource_owner = 2;
    alice.stand = 3;
    alice.expression = 4;
    alice.scene = -1;
    alice.ping = 42;
    alice.in_game = 1;
    alice.joined = 1;
    alice.synced = 1;
    wire_copy(alice.nickname, name_capacity, "Alice");
    wire_copy(alice.character_id, id_capacity, "character_001");
    wire_copy(alice.character_name, name_capacity, "Alice Prime");
    alice.color[0] = 10;
    alice.color[1] = 20;
    alice.color[2] = 30;
    alice.virtual_role = 1;
    alice.observer = 0;
    manotete::game::net::message_player &bob = state.players[1];
    bob.id = 5;
    bob.scene = 2;
    bob.observer = 1;
    wire_copy(bob.nickname, name_capacity, "Bob");
    return value;
}

std::string player_text(const char *field, std::size_t size) {
    return std::string(wire_text(field, size));
}

event roundtrip(const event &value) {
    event decoded;
    REQUIRE(decode_event(encode_event(value), decoded));
    return decoded;
}

} // namespace

TEST_CASE("recording names sanitize components and keep milliseconds",
          "[recording]") {
    REQUIRE(recordings_root("C:/user") == "C:/user/recordings");

    const std::string name =
        recording_name("a<b>c:d\"e/f\\g|h?i*j", "  map  ", 1700000000123);

    REQUIRE(name.rfind("a_b_c_d_e_f_g_h_i_j-map-", 0) == 0);
    const std::string stamp = name.substr(name.size() - 23);
    REQUIRE(stamp.size() == 23);

    constexpr std::size_t digit_positions[] = {0, 1,  2,  3,  5,  6,  8,
                                               9, 11, 12, 14, 15, 17, 18};

    for (std::size_t index : digit_positions) {
        REQUIRE(digit_at(stamp, index));
    }

    REQUIRE(stamp[4] == '-');
    REQUIRE(stamp[7] == '-');
    REQUIRE(stamp[10] == '_');
    REQUIRE(stamp[13] == '-');
    REQUIRE(stamp[16] == '-');
    REQUIRE(stamp[19] == '-');
    REQUIRE(stamp.substr(20) == "123");
    REQUIRE(recording_name("a\nb\tc", "m", 0).rfind("a_b_c-m-", 0) == 0);
    REQUIRE(recording_name("", "", 0).rfind("room-map-", 0) == 0);
    REQUIRE(recording_name("   ", "   ", 0).rfind("room-map-", 0) == 0);

    REQUIRE(recording_name("  hi there  ", " m ", 0).rfind("hi there-m-", 0) ==
            0);
}

TEST_CASE("unique recording names append a counter", "[recording]") {
    const temp_dir root_temp;
    const std::string &root = root_temp.path();
    REQUIRE(unique_recording_name(root, "session") == "session");
    std::error_code error;
    fs::create_directories(file::native_path(root + "/session"), error);
    REQUIRE_FALSE(error);
    REQUIRE(unique_recording_name(root, "session") == "session (2)");
    fs::create_directories(file::native_path(root + "/session (2)"), error);
    REQUIRE_FALSE(error);
    REQUIRE(unique_recording_name(root, "session") == "session (3)");
}

TEST_CASE("recording manifests round trip and reject another version",
          "[recording]") {
    REQUIRE(format_version == 2);
    const temp_dir directory_temp;
    const std::string &directory = directory_temp.path();
    const manifest value = sample_manifest();
    std::string error;
    REQUIRE(write_manifest(directory, value, error));
    REQUIRE(error.empty());
    manifest loaded;
    REQUIRE(read_manifest(directory, loaded, error));
    REQUIRE(error.empty());
    REQUIRE(loaded.format_version == value.format_version);
    REQUIRE(loaded.protocol_version == value.protocol_version);
    REQUIRE(loaded.name == value.name);
    REQUIRE(loaded.room_name == value.room_name);
    REQUIRE(loaded.map_id == value.map_id);
    REQUIRE(loaded.map_name == value.map_name);
    REQUIRE(loaded.start_ms == value.start_ms);
    REQUIRE(loaded.end_ms == value.end_ms);
    REQUIRE(loaded.duration_ms == value.duration_ms);
    REQUIRE(loaded.thumbnail == value.thumbnail);
    REQUIRE(loaded.voice_synthesis == value.voice_synthesis);
    REQUIRE(loaded.recovered == value.recovered);
    manifest legacy = value;
    legacy.format_version = 1;
    REQUIRE(write_manifest(directory, legacy, error));
    REQUIRE(read_manifest(directory, loaded, error));
    REQUIRE(loaded.format_version == 1);
    REQUIRE(loaded.duration_ms == value.duration_ms);
    manifest wrong_version = value;
    wrong_version.format_version = format_version + 1;
    REQUIRE(write_manifest(directory, wrong_version, error));
    REQUIRE_FALSE(read_manifest(directory, loaded, error));

    REQUIRE(error ==
            localized(manotete::engine::i18n::key::packageErrorFormat));

    const temp_dir missing_temp;
    const std::string &missing = missing_temp.path();
    REQUIRE_FALSE(read_manifest(missing, loaded, error));
    REQUIRE(error == localized(manotete::engine::i18n::key::packageErrorOpen));

    write_file(missing + "/manifest.json", "{ this is not json");

    REQUIRE_FALSE(read_manifest(missing, loaded, error));

    REQUIRE(error ==
            localized(manotete::engine::i18n::key::packageErrorFormat));
}

TEST_CASE("recording map definitions round trip", "[recording]") {
    const temp_dir directory_temp;
    const std::string &directory = directory_temp.path();
    map_definition value;
    value.id = "map_001";
    value.name = "Sunset Hall";
    value.thumbnail = "maps/map_001/thumbnail.webp";
    value.spawn_scene = 1;
    scene_definition hall;
    hall.name = "hall";
    hall.image = "maps/map_001/hall.webp";
    hall.position = {1.5f, -2.25f, 3.0f};
    hall.yaw = 0.75f;
    hall.indoor_echo = true;
    hall.adjacent = {1, 2};
    hall.music_id = "theme";
    scene_definition garden;
    garden.name = "garden";
    garden.image = "maps/map_001/garden.webp";
    garden.indoor_echo = false;
    garden.adjacent = {0};

    value.scenes = {hall, garden};

    music_definition theme;
    theme.id = "theme";
    theme.name = "Theme";
    theme.rel = "maps/map_001/music/theme.ogg";
    theme.gain = 0.5f;
    theme.global = true;
    value.musics = {theme};

    std::string error;
    REQUIRE(write_map_definition(directory, value, error));
    REQUIRE(error.empty());
    map_definition loaded;
    REQUIRE(read_map_definition(directory, loaded, error));
    REQUIRE(error.empty());
    REQUIRE(loaded.id == value.id);
    REQUIRE(loaded.name == value.name);
    REQUIRE(loaded.thumbnail == value.thumbnail);
    REQUIRE(loaded.spawn_scene == value.spawn_scene);
    REQUIRE(loaded.scenes.size() == 2);
    REQUIRE(loaded.scenes[0].name == hall.name);
    REQUIRE(loaded.scenes[0].image == hall.image);
    REQUIRE(loaded.scenes[0].position == hall.position);
    REQUIRE(loaded.scenes[0].yaw == hall.yaw);
    REQUIRE(loaded.scenes[0].indoor_echo == hall.indoor_echo);
    REQUIRE(loaded.scenes[0].adjacent == hall.adjacent);
    REQUIRE(loaded.scenes[0].music_id == hall.music_id);
    REQUIRE(loaded.scenes[1].name == garden.name);
    REQUIRE(loaded.musics.size() == 1);
    REQUIRE(loaded.musics[0].id == theme.id);
    REQUIRE(loaded.musics[0].name == theme.name);
    REQUIRE(loaded.musics[0].rel == theme.rel);
    REQUIRE(loaded.musics[0].gain == theme.gain);
    REQUIRE(loaded.musics[0].global == theme.global);
    const temp_dir missing_temp;
    const std::string &missing = missing_temp.path();
    REQUIRE_FALSE(read_map_definition(missing, loaded, error));
    REQUIRE(error == localized(manotete::engine::i18n::key::packageErrorOpen));

    write_file(missing + "/map.json", "{ broken");

    REQUIRE_FALSE(read_map_definition(missing, loaded, error));

    REQUIRE(error ==
            localized(manotete::engine::i18n::key::packageErrorFormat));
}

TEST_CASE("recording character definitions append and read back",
          "[recording]") {
    const temp_dir directory_temp;
    const std::string &directory = directory_temp.path();
    character_definition alice;
    alice.id = "character_001";
    alice.name = "Alice";
    alice.color = {10, 20, 30};

    expression smile;
    smile.name = "smile";
    smile.rel = "characters/character_001/smile.webp";
    alice.expressions.push_back(smile);
    expression sad;
    sad.name = "sad";
    sad.rel = "characters/character_001/sad.webp";
    alice.expressions.push_back(sad);
    character_definition bob;
    bob.id = "character_002";
    bob.name = "Bob";
    bob.color = {200, 100, 50};
    bob.humanoid = false;
    std::string error;
    REQUIRE(append_character_definition(directory, alice, error));
    REQUIRE(append_character_definition(directory, bob, error));
    REQUIRE(error.empty());
    std::vector<character_definition> loaded;
    REQUIRE(read_character_definitions(directory, loaded, error));
    REQUIRE(error.empty());
    REQUIRE(loaded.size() == 2);
    REQUIRE(loaded[0].id == alice.id);
    REQUIRE(loaded[0].name == alice.name);
    REQUIRE(loaded[0].color == alice.color);
    REQUIRE(loaded[0].humanoid);
    REQUIRE(loaded[0].expressions.size() == 2);
    REQUIRE(loaded[0].expressions[0].name == "smile");

    REQUIRE(loaded[0].expressions[0].rel ==
            "characters/character_001/smile.webp");

    REQUIRE(loaded[1].id == bob.id);
    REQUIRE_FALSE(loaded[1].humanoid);
    REQUIRE(loaded[1].expressions.empty());

    append_text(directory + "/characters.jsonl", "{\"id\":\"torn");
    loaded.clear();
    REQUIRE(read_character_definitions(directory, loaded, error));
    REQUIRE(loaded.size() == 2);
    const temp_dir missing_temp;
    const std::string &missing = missing_temp.path();
    loaded.clear();
    REQUIRE(read_character_definitions(missing, loaded, error));
    REQUIRE(loaded.empty());
}

TEST_CASE("recording character batches retry after a failed write",
          "[recording]") {
    const temp_dir directory_temp;
    const std::string &directory = directory_temp.path();
    const std::string characters = file::join(directory, "characters.jsonl");
    std::error_code error;
    fs::create_directories(file::native_path(characters), error);
    REQUIRE_FALSE(error);

    std::atomic<int> failures{0};
    journal_setup setup;
    setup.directory = directory;
    setup.events_path = file::join(directory, "events.jsonl");
    setup.meta.format_version = format_version;
    setup.meta.protocol_version = static_cast<int>(protocol_version);
    setup.worker_count = 1;

    setup.report_failure = [&failures](std::string) {
        failures.fetch_add(1, std::memory_order_relaxed);
    };

    setup.failed = [&failures]() {
        return failures.load(std::memory_order_relaxed) > 0;
    };

    capture_journal journal(std::move(setup));
    character_definition alice;
    alice.id = "character_001";
    alice.name = "Alice";
    character_definition bob;
    bob.id = "character_002";
    bob.name = "Bob";
    journal.append_character(alice);
    journal.append_character(bob);

    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::seconds(10);

    while (failures.load(std::memory_order_relaxed) == 0) {
        if (std::chrono::steady_clock::now() >= deadline) {
            FAIL("the character write never reported its failure");
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    fs::remove_all(file::native_path(characters), error);
    REQUIRE_FALSE(error);
    character_definition carol;
    carol.id = "character_003";
    carol.name = "Carol";
    journal.append_character(carol);
    journal.finish(0, 0);
    REQUIRE(journal.wait_finished(std::chrono::seconds(10)));
    std::vector<character_definition> loaded;
    std::string read_error;
    REQUIRE(read_character_definitions(directory, loaded, read_error));
    REQUIRE(read_error.empty());
    REQUIRE(loaded.size() == 3);
    REQUIRE(loaded[0].id == alice.id);
    REQUIRE(loaded[1].id == bob.id);
    REQUIRE(loaded[2].id == carol.id);
}

TEST_CASE("recording journals append and read events", "[recording]") {
    const temp_dir root_temp;
    const std::string &root = root_temp.path();
    const std::string path = root + "/events.jsonl";
    event room = sample_room_event();
    event chat;
    chat.time_ms = 2000;
    chat.kind = event_kind::Chat;
    chat.chat.speaker = 1;
    chat.chat.scene = 2;
    chat.chat.text = "hello";
    event voice;
    voice.time_ms = 2500;
    voice.kind = event_kind::Voice;
    voice.voice.speaker = 1;
    voice.voice.scene = 2;
    voice.voice.utterance = 9;
    voice.voice.start_ms = 2400;
    voice.voice.duration_ms = 800;
    voice.voice.file = "v001.mp3";
    event status;
    status.time_ms = 2600;
    status.kind = event_kind::VoiceStatus;
    status.status.speaker = 1;
    status.status.scene = 2;
    status.status.phase = 2;
    event music;
    music.time_ms = 2700;
    music.kind = event_kind::Music;
    music.music.index = 3;

    const std::vector<std::string> lines = {
        encode_event(room), encode_event(chat), encode_event(voice),
        encode_event(status), encode_event(music)};

    REQUIRE(append_events(path, lines));
    std::vector<event> loaded;
    std::string error;
    REQUIRE(read_events(path, loaded, error));
    REQUIRE(error.empty());
    REQUIRE(loaded.size() == 5);
    REQUIRE(loaded[0].kind == event_kind::Room);
    REQUIRE(loaded[1].kind == event_kind::Chat);
    REQUIRE(loaded[2].kind == event_kind::Voice);
    REQUIRE(loaded[3].kind == event_kind::VoiceStatus);
    REQUIRE(loaded[4].kind == event_kind::Music);
    REQUIRE(loaded[1].chat.text == "hello");
    REQUIRE(loaded[2].voice.file == "v001.mp3");
    REQUIRE(loaded[3].status.phase == 2);
    REQUIRE(loaded[4].music.index == 3);

    REQUIRE(append_events(path, {"\n"}));
    loaded.clear();
    REQUIRE(read_events(path, loaded, error));
    REQUIRE(loaded.size() == 5);

    REQUIRE(append_events(path, {"{\"t\":1,\"k\":\"chat\""}));
    loaded.clear();
    REQUIRE(read_events(path, loaded, error));
    REQUIRE(loaded.size() == 5);
    const std::string broken = root + "/broken.jsonl";

    REQUIRE(
        append_events(broken, {lines[0], "this is not an event\n", lines[1]}));

    loaded.clear();
    REQUIRE_FALSE(read_events(broken, loaded, error));

    REQUIRE(error ==
            localized(manotete::engine::i18n::key::packageErrorFormat));

    REQUIRE_FALSE(read_events(root + "/missing.jsonl", loaded, error));
    REQUIRE(error == localized(manotete::engine::i18n::key::packageErrorOpen));
}

TEST_CASE("recording events round trip every kind", "[recording]") {
    const event room = sample_room_event();
    const std::string line = encode_event(room);
    REQUIRE(line.back() == '\n');
    const json parsed = json::parse(line);

    const std::vector<std::pair<std::string, json>> room_fields{
        {"t", 1234},
        {"k", "room"},
        {"room_name", "room one"},
        {"map_id", "map_001"},
        {"map_name", "Sunset Hall"},
        {"capacity", 8},
        {"count", 2},
        {"voice_synthesis", true},
        {"voice_translation", true},
        {"voice_online", true},
        {"mt_online", false},
    };

    for (const auto &[key, expected] : room_fields) {
        REQUIRE(parsed[key] == expected);
    }

    REQUIRE(parsed["players"].is_array());
    REQUIRE(parsed["players"].size() == 2);

    const std::vector<std::pair<std::string, json>> player_fields{
        {"id", 1},
        {"resource_owner", 2},
        {"stand", 3},
        {"expression", 4},
        {"scene", -1},
        {"ping", 42},
        {"in_game", 1},
        {"joined", 1},
        {"synced", 1},
        {"nickname", "Alice"},
        {"character_id", "character_001"},
        {"character_name", "Alice Prime"},
        {"virtual_role", 1},
        {"observer", 0},
    };

    for (const auto &[key, expected] : player_fields) {
        REQUIRE(parsed["players"][0][key] == expected);
    }

    REQUIRE(parsed["players"][0]["color"] == json{10, 20, 30});
    REQUIRE(parsed["players"][1]["observer"] == 1);
    const event decoded = roundtrip(room);
    REQUIRE(decoded.time_ms == room.time_ms);
    REQUIRE(decoded.kind == event_kind::Room);
    const auto &state = decoded.room.state;
    REQUIRE(player_text(state.room_name, name_capacity) == "room one");
    REQUIRE(player_text(state.map_id, id_capacity) == "map_001");
    REQUIRE(state.capacity == 8);
    REQUIRE(state.count == 2);
    REQUIRE(state.voice_synthesis == 1);
    REQUIRE(state.voice_translation == 1);
    REQUIRE(state.voice_online == 1);
    REQUIRE(state.mt_online == 0);
    REQUIRE(player_text(state.players[0].nickname, name_capacity) == "Alice");

    REQUIRE(player_text(state.players[0].character_id, id_capacity) ==
            "character_001");

    REQUIRE(player_text(state.players[0].character_name, name_capacity) ==
            "Alice Prime");

    REQUIRE(state.players[0].scene == -1);
    REQUIRE(state.players[0].color[2] == 30);
    REQUIRE(state.players[0].virtual_role == 1);
    REQUIRE(state.players[0].joined == 1);
    REQUIRE(state.players[1].observer == 1);
    json legacy = parsed;
    legacy["players"][0].erase("joined");
    legacy["players"][1].erase("joined");
    event legacy_event;
    REQUIRE(decode_event(legacy.dump(), legacy_event));
    REQUIRE(legacy_event.room.state.players[0].joined == 1);
    REQUIRE(legacy_event.room.state.players[1].joined == 0);
    json clamped = parsed;
    clamped["count"] = 1000;
    event clamped_event;
    REQUIRE(decode_event(clamped.dump(), clamped_event));

    REQUIRE(clamped_event.room.state.count ==
            static_cast<std::uint32_t>(max_players));

    event chat;
    chat.time_ms = 2000;
    chat.kind = event_kind::Chat;
    chat.chat.speaker = 7;
    chat.chat.scene = 3;
    chat.chat.text = "hello";
    const event chat_decoded = roundtrip(chat);
    REQUIRE(chat_decoded.kind == event_kind::Chat);
    REQUIRE(chat_decoded.chat.speaker == 7);
    REQUIRE(chat_decoded.chat.scene == 3);
    REQUIRE(chat_decoded.chat.text == "hello");
    chat.chat.utterance = 33;
    REQUIRE(roundtrip(chat).chat.utterance == 33);
    chat.chat.preset_voiced = true;
    REQUIRE(roundtrip(chat).chat.preset_voiced);
    event legacy_chat_decoded;

    REQUIRE(decode_event(
        R"({"t":2000,"k":"chat","speaker":7,"scene":3,"text":"hello"})",
        legacy_chat_decoded));

    REQUIRE(legacy_chat_decoded.kind == event_kind::Chat);
    REQUIRE(legacy_chat_decoded.chat.utterance == 0);
    REQUIRE_FALSE(legacy_chat_decoded.chat.preset_voiced);
    REQUIRE(legacy_chat_decoded.chat.text == "hello");
    event broadcast;
    broadcast.time_ms = 2500;
    broadcast.kind = event_kind::Chat;
    broadcast.chat.speaker = 0;
    broadcast.chat.scene = -1;
    broadcast.chat.text = "attention everyone";
    const event broadcast_decoded = roundtrip(broadcast);
    REQUIRE(broadcast_decoded.kind == event_kind::Chat);
    REQUIRE(broadcast_decoded.chat.speaker == 0);
    REQUIRE(broadcast_decoded.chat.scene == -1);
    REQUIRE(broadcast_decoded.chat.text == "attention everyone");
    event voice;
    voice.time_ms = 3000;
    voice.kind = event_kind::Voice;
    voice.voice.speaker = 7;
    voice.voice.scene = 3;
    voice.voice.utterance = 12;
    voice.voice.start_ms = 2900;
    voice.voice.duration_ms = 700;
    voice.voice.file = "v001.mp3";
    const event voice_decoded = roundtrip(voice);
    REQUIRE(voice_decoded.kind == event_kind::Voice);
    REQUIRE(voice_decoded.voice.utterance == 12);
    REQUIRE(voice_decoded.voice.start_ms == 2900);
    REQUIRE(voice_decoded.voice.duration_ms == 700);
    REQUIRE(voice_decoded.voice.file == "v001.mp3");
    event status;
    status.time_ms = 3100;
    status.kind = event_kind::VoiceStatus;
    status.status.speaker = 7;
    status.status.scene = 3;
    status.status.phase = 1;
    const event status_decoded = roundtrip(status);
    REQUIRE(status_decoded.kind == event_kind::VoiceStatus);
    REQUIRE(status_decoded.status.speaker == 7);
    REQUIRE(status_decoded.status.scene == 3);
    REQUIRE(status_decoded.status.phase == 1);
    event music;
    music.time_ms = 3200;
    music.kind = event_kind::Music;
    music.music.index = 5;
    const event music_decoded = roundtrip(music);
    REQUIRE(music_decoded.kind == event_kind::Music);
    REQUIRE(music_decoded.music.index == 5);
    event rejected;

    const std::vector<std::string> bad_lines{
        "",
        "{}",
        R"({"t":1})",
        R"({"t":1,"k":"chat"})",
        R"({"t":1,"k":"chat","speaker":0,"scene":0,"text":5})",
        R"("a string")",
        R"({"t":"bad","k":"room"})"};

    for (const std::string &bad : bad_lines) {
        REQUIRE_FALSE(decode_event(bad, rejected));
    }

    REQUIRE(decode_event(R"({"t":1,"k":"futureKind"})", rejected));
    REQUIRE(rejected.kind == event_kind::Unknown);
    REQUIRE(rejected.time_ms == 1);
}
