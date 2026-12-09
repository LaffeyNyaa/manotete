#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include "manotete/engine/media/audio.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/play/room.h"
#include "manotete/game/recording/definition.h"
#include "manotete/game/recording/event.h"
#include "manotete/game/recording/library_worker.h"
#include "manotete/game/recording/manifest.h"
#include "manotete/game/recording/paths.h"
#include "manotete/game/recording/recorder.h"
#include "manotete/game/recording/replay_state.h"
#include "manotete/tests/test_temp_dir.h"

namespace {

using namespace manotete;
using namespace manotete::game;
constexpr std::uint32_t hero_id = 7;

net::message_player hero_player(int scene) {
    net::message_player player{};
    player.id = hero_id;
    player.scene = scene;
    player.in_game = 1;
    player.joined = 1;
    player.color[0] = 10;
    player.color[1] = 20;
    player.color[2] = 30;
    net::wire_copy(player.nickname, net::name_capacity, "alice");
    net::wire_copy(player.character_id, net::id_capacity, "hero");
    net::wire_copy(player.character_name, net::name_capacity, "Alice");
    return player;
}

recording::event room_event(std::uint64_t time_ms, int scene) {
    recording::event value;
    value.time_ms = time_ms;
    value.kind = recording::event_kind::Room;
    net::message_room_state &state = value.room.state;
    net::wire_copy(state.room_name, net::name_capacity, "Test Room");
    net::wire_copy(state.map_id, net::id_capacity, "test-map");
    net::wire_copy(state.map_name, net::name_capacity, "Test Map");
    state.capacity = 4;
    state.count = 1;
    state.voice_synthesis = 1;
    state.players[0] = hero_player(scene);
    return value;
}

recording::event chat_event(std::uint64_t time_ms, std::int32_t scene,
                            const std::string &text) {
    recording::event value;
    value.time_ms = time_ms;
    value.kind = recording::event_kind::Chat;
    value.chat.speaker = hero_id;
    value.chat.scene = scene;
    value.chat.text = text;
    return value;
}

recording::event voice_event(std::uint64_t time_ms, std::uint32_t utterance,
                             std::uint64_t start_ms,
                             std::uint64_t duration_ms) {
    recording::event value;
    value.time_ms = time_ms;
    value.kind = recording::event_kind::Voice;
    value.voice.speaker = hero_id;
    value.voice.scene = 0;
    value.voice.utterance = utterance;
    value.voice.start_ms = start_ms;
    value.voice.duration_ms = duration_ms;
    value.voice.file = "one.mp3";
    return value;
}

recording::event music_event(std::uint64_t time_ms, std::uint32_t index) {
    recording::event value;
    value.time_ms = time_ms;
    value.kind = recording::event_kind::Music;
    value.music.index = index;
    return value;
}

recording::event status_event(std::uint64_t time_ms) {
    recording::event value;
    value.time_ms = time_ms;
    value.kind = recording::event_kind::VoiceStatus;
    value.status.speaker = hero_id;
    value.status.scene = 1;
    value.status.phase = 1;
    return value;
}

void write_recording(const std::string &directory) {
    recording::map_definition map;
    map.id = "test-map";
    map.name = "Test Map";
    map.spawn_scene = 0;
    map.thumbnail = "map/thumbnail.png";
    recording::scene_definition hall;
    hall.name = "Hall";
    hall.image = "scenes/hall.png";
    hall.position = {0.0f, 0.0f, 0.0f};
    hall.adjacent = {1};
    hall.music_id = "theme";
    recording::scene_definition yard;
    yard.name = "Yard";
    yard.image = "scenes/yard.png";
    yard.position = {0.0f, 0.0f, 20.0f};
    yard.adjacent = {0};

    map.scenes = {hall, yard};

    recording::music_definition theme;
    theme.id = "theme";
    theme.name = "Theme";
    theme.rel = "music/theme.mp3";
    map.musics = {theme};

    std::string error;
    REQUIRE(recording::write_map_definition(directory, map, error));
    recording::character_definition hero;
    hero.id = "hero";
    hero.name = "Alice";
    hero.color = {10, 20, 30};
    hero.humanoid = false;
    play::expression expression;
    expression.name = "Normal";
    expression.rel = "characters/hero/normal.png";
    hero.expressions = {expression};

    REQUIRE(recording::append_character_definition(directory, hero, error));

    std::vector<recording::event> events{room_event(0, 0),
                                         chat_event(500, 0, "hello"),
                                         room_event(1000, 1),
                                         voice_event(1000, 1, 1000, 2000),
                                         chat_event(1500, 1, "moved"),
                                         music_event(1750, 2),
                                         music_event(2450, 4),
                                         voice_event(2500, 2, 2500, 700),
                                         status_event(2500)};

    std::string text;

    for (const recording::event &value : events) {
        text += recording::encode_event(value);
    }

    REQUIRE(engine::platform::file::write_text(
        engine::platform::file::join(directory, recording::events_name), text));

    const std::string voices =
        engine::platform::file::join(directory, recording::voices_name);

    REQUIRE(engine::platform::file::make_dir(voices));

    REQUIRE(engine::platform::file::write_text(
        engine::platform::file::join(voices, "one.mp3"), ""));
}

struct recording_fixture {
    std::string directory = manotete::tests::make_temp_dir();
    recording::replay_source source;
    std::string error;

    recording_fixture() {
        write_recording(directory);

        const bool loaded =
            recording::load_replay_source(directory, source, error);

        INFO(error);
        REQUIRE(loaded);
    }

    ~recording_fixture() { manotete::tests::remove_temp_dir(directory); }
};

std::size_t voice_index(const recording::replay_source &source,
                        std::uint32_t utterance) {
    for (std::size_t index = 0; index < source.events.size(); ++index) {
        const recording::event &value = source.events[index];

        if (value.kind == recording::event_kind::Voice &&
            value.voice.utterance == utterance) {
            return index;
        }
    }

    return source.events.size();
}

} // namespace

TEST_CASE("replaying a recording builds its observer base room",
          "[recording][replay]") {
    recording_fixture fixture;
    const play::room base = recording::base_room(fixture.source, 1);
    REQUIRE(base.observer);
    REQUIRE(base.self_id == 0);
    REQUIRE(base.listener_scene == 0);
    REQUIRE(base.map_loaded);
    REQUIRE(base.players.empty());
    REQUIRE(base.map.scenes.size() == 2);
    REQUIRE(base.map.spawn_scene == 0);
    REQUIRE(base.map.musics.size() == 1);
    REQUIRE(base.map.scenes[0].image.find("hall.png") != std::string::npos);
    REQUIRE(base.map.scenes[1].image.find("yard.png") != std::string::npos);
    REQUIRE(base.map.scenes[0].image.find("assets") != std::string::npos);
    REQUIRE(base.map.musics[0].path.find("theme.mp3") != std::string::npos);

    const auto hero = std::find_if(fixture.source.characters.begin(),
                                   fixture.source.characters.end(),
                                   [](const play::character &candidate) {
                                       return candidate.id == "hero";
                                   });

    REQUIRE(hero != fixture.source.characters.end());
    REQUIRE(hero->loaded);
    REQUIRE(hero->name == "Alice");
    REQUIRE(hero->color[0] == 10);
    REQUIRE_FALSE(hero->humanoid);
    REQUIRE(hero->voice.empty());
    REQUIRE(hero->expressions.size() == 1);
    REQUIRE(hero->expressions[0].path.find("normal.png") != std::string::npos);
    REQUIRE(fixture.source.duration_ms == 2500);

    REQUIRE(fixture.source.available_utterances ==
            std::vector<std::uint32_t>{1, 2});
}

TEST_CASE("a room journal keeps its markers and stays backward compatible",
          "[recording][replay]") {
    recording::event value = room_event(0, 0);
    value.room.state.players[0].bot = 1;
    value.room.state.voice_fish = 1;

    SECTION("round trip") {
        recording::event decoded;

        REQUIRE(
            recording::decode_event(recording::encode_event(value), decoded));

        REQUIRE(decoded.kind == recording::event_kind::Room);
        REQUIRE(decoded.room.state.players[0].bot == 1);
        REQUIRE(decoded.room.state.voice_fish == 1);
    }

    SECTION("written before the markers") {
        nlohmann::ordered_json root =
            nlohmann::ordered_json::parse(recording::encode_event(value));

        root.erase("voice_fish");
        root["players"][0].erase("bot");
        recording::event decoded;
        REQUIRE(recording::decode_event(root.dump(), decoded));
        REQUIRE(decoded.kind == recording::event_kind::Room);
        REQUIRE(decoded.room.state.players[0].id == hero_id);
        REQUIRE(decoded.room.state.players[0].bot == 0);
        REQUIRE_FALSE(decoded.room.state.voice_fish);
    }
}

TEST_CASE("replay applies journal events up to the playhead time",
          "[recording][replay]") {
    recording_fixture fixture;
    play::room room = recording::base_room(fixture.source, 1);
    recording::replay_cursor cursor;
    recording::apply_events_up_to(room, fixture.source, 600, cursor);
    REQUIRE(cursor.next_event == 2);
    REQUIRE(cursor.dialog_time_ms == 500);
    REQUIRE(room.players.size() == 1);
    REQUIRE(room.players[0].info.id == hero_id);
    REQUIRE(room.players[0].info.scene == 0);
    REQUIRE(room.players[0].character.loaded);
    REQUIRE(room.players[0].character.name == "Alice");
    REQUIRE(room.dialog_text == "hello");
    REQUIRE(room.dialog_active);
    REQUIRE(room.dialog_generation == 1);
    REQUIRE(room.history.size() == 1);
    REQUIRE(room.history[0].text == "hello");
    REQUIRE_FALSE(room.history[0].distant);
    recording::apply_events_up_to(room, fixture.source, 1600, cursor);
    REQUIRE(cursor.next_event == 5);
    REQUIRE(room.players[0].info.scene == 1);
    REQUIRE(room.dialog_text == "hello");
    REQUIRE(cursor.dialog_time_ms == 500);
    REQUIRE(room.history.size() == 1);
    recording::apply_events_up_to(room, fixture.source, 2500, cursor);
    REQUIRE(cursor.next_event == 9);
    REQUIRE(room.voice_status.speaker == hero_id);
    REQUIRE(room.voice_status.scene == 1);
    REQUIRE(room.voice_status.phase == net::voice_status_phase::Translating);
    REQUIRE(room.dialog_generation == 1);
}

TEST_CASE("replay music index follows the journal at seek targets",
          "[recording][replay]") {
    recording_fixture fixture;

    REQUIRE(recording::music_index_at(fixture.source, 0) ==
            net::no_music_index);

    REQUIRE(recording::music_index_at(fixture.source, 1749) ==
            net::no_music_index);

    REQUIRE(recording::music_index_at(fixture.source, 1750) == 2);
    REQUIRE(recording::music_index_at(fixture.source, 2449) == 2);
    REQUIRE(recording::music_index_at(fixture.source, 2500) == 4);
    play::room room = recording::base_room(fixture.source, 1);
    recording::replay_cursor cursor;
    recording::apply_events_up_to(room, fixture.source, 1800, cursor);
    REQUIRE(room.global_music_index == 2);

    const play::room sought = recording::derive_room(
        fixture.source, 1, false, 2500, room.next_history_revision, cursor);

    REQUIRE(sought.global_music_index == 4);
}

TEST_CASE("replayed speech follows the audibility of the listener scene",
          "[recording][replay]") {
    recording_fixture fixture;
    recording::replay_cursor cursor;

    /** A caller carries the seed from the room it last showed, exactly as the
        playback does, so each derivation continues the revision count. */
    std::uint64_t revision_seed = 1;

    const play::room yard = recording::derive_room(fixture.source, 1, false,
                                                   600, revision_seed, cursor);

    REQUIRE(yard.listener_scene == 1);
    REQUIRE(yard.observer);
    REQUIRE(yard.dialog_text.empty());
    REQUIRE(yard.history.empty());
    REQUIRE(yard.dialog_generation == 0);
    REQUIRE(cursor.dialog_time_ms == 0);

    revision_seed = yard.next_history_revision;

    const play::room yard_later = recording::derive_room(
        fixture.source, 1, false, 1600, revision_seed, cursor);

    REQUIRE(yard_later.dialog_text == "moved");
    REQUIRE(yard_later.history.size() == 1);
    REQUIRE(yard_later.history[0].text == "moved");
    REQUIRE_FALSE(yard_later.history[0].distant);
    REQUIRE(cursor.dialog_time_ms == 1500);
    REQUIRE(yard_later.history_revision != yard.history_revision);

    revision_seed = yard_later.next_history_revision;

    const play::room hall_later = recording::derive_room(
        fixture.source, 0, false, 1600, revision_seed, cursor);

    REQUIRE(hall_later.dialog_text == "hello");
    REQUIRE(hall_later.history.size() == 1);
    REQUIRE(hall_later.history[0].text == "hello");
    REQUIRE(cursor.dialog_time_ms == 500);
    REQUIRE(hall_later.history_revision > yard_later.history_revision);
}

TEST_CASE("voice overlap search covers before, inside and after a clip",
          "[recording][replay]") {
    recording_fixture fixture;
    const std::size_t first = voice_index(fixture.source, 1);
    const std::size_t second = voice_index(fixture.source, 2);
    REQUIRE(first < fixture.source.events.size());
    REQUIRE(second < fixture.source.events.size());
    REQUIRE(recording::voices_at(fixture.source.events, 999).empty());

    REQUIRE(recording::voices_at(fixture.source.events, 1000) ==
            std::vector<std::size_t>{first});

    const std::vector<std::size_t> mid =
        recording::voices_at(fixture.source.events, 1500);

    REQUIRE(mid.size() == 1);
    REQUIRE(fixture.source.events[mid[0]].voice.utterance == 1);

    REQUIRE(recording::voices_at(fixture.source.events, 2600) ==
            std::vector<std::size_t>{first, second});

    REQUIRE(recording::voices_at(fixture.source.events, 3000) ==
            std::vector<std::size_t>{second});

    REQUIRE(recording::voices_at(fixture.source.events, 3200).empty());
}

TEST_CASE("seek targets clamp to the recording duration",
          "[recording][replay]") {
    REQUIRE(recording::seek_time_ms(-2.0, 5000) == 0);
    REQUIRE(recording::seek_time_ms(0.0, 5000) == 0);
    REQUIRE(recording::seek_time_ms(1.25, 5000) == 1250);
    REQUIRE(recording::seek_time_ms(2.5, 5000) == 2500);
    REQUIRE(recording::seek_time_ms(4.5, 5000) == 4500);
    REQUIRE(recording::seek_time_ms(5.0, 5000) == 5000);
    REQUIRE(recording::seek_time_ms(42.0, 5000) == 5000);
    REQUIRE(recording::seek_time_ms(3.0, 0) == 0);
}

TEST_CASE("recorded voice trimming starts a clip at an offset",
          "[recording][replay]") {
    engine::media::clip clip;
    clip.sample_rate = 1000;
    clip.samples.resize(100);

    for (std::size_t index = 0; index < clip.samples.size(); ++index) {
        clip.samples[index] = static_cast<float>(index);
    }

    REQUIRE(recording::trim_voice(clip, 0).samples.size() == 100);
    const engine::media::clip trimmed = recording::trim_voice(clip, 25);
    REQUIRE(trimmed.sample_rate == 1000);
    REQUIRE(trimmed.samples.size() == 75);
    REQUIRE(trimmed.samples.front() == 25.0f);
    REQUIRE(recording::trim_voice(clip, 100).samples.empty());
    REQUIRE(recording::trim_voice(clip, 4000).samples.empty());
    engine::media::clip long_clip;
    long_clip.sample_rate = 48000;

    long_clip.samples.resize(96'000);
    REQUIRE(recording::trim_voice(long_clip, 1000).samples.size() == 48'000);
}

TEST_CASE("a legacy journal pairs a chat line with its following voice",
          "[recording][replay]") {
    recording::event first_chat = chat_event(1000, 0, "hello");
    recording::event second_chat = chat_event(1300, 0, "again");
    recording::event voiced_chat = chat_event(1500, 0, "already voiced");
    voiced_chat.chat.utterance = 20;
    recording::event earlier = voice_event(900, 5, 800, 300);
    recording::event wrong_speaker = voice_event(1100, 6, 1050, 300);
    wrong_speaker.voice.speaker = hero_id + 1;
    recording::event first_match = voice_event(1150, 7, 1100, 300);
    recording::event second_match = voice_event(1200, 8, 1160, 300);
    recording::event too_early = voice_event(1400, 9, 1250, 300);

    std::vector<recording::event> events{
        first_chat,   earlier,     wrong_speaker, first_match,
        second_match, second_chat, too_early,     voiced_chat};

    recording::pair_legacy_voice_utterances(events);
    REQUIRE(events[0].chat.utterance == 7);
    REQUIRE(events[0].kind == recording::event_kind::Chat);
    REQUIRE(events[5].chat.utterance == 0);
    REQUIRE(events[3].voice.utterance == 7);
    REQUIRE(events[4].voice.utterance == 8);
    REQUIRE(events[6].voice.utterance == 9);
    REQUIRE(events[7].chat.utterance == 20);
}

TEST_CASE("recovering a legacy recording keeps its voice pairing",
          "[recording][replay]") {
    const std::string root = manotete::tests::make_temp_dir();

    const std::string directory =
        engine::platform::file::join(root, "legacy-session");

    write_recording(directory);
    recording::manifest legacy;
    legacy.format_version = recording::legacy_format_version;
    legacy.protocol_version = static_cast<int>(net::protocol_version) - 1;
    legacy.name = "legacy-session";
    legacy.room_name = "Test Room";
    legacy.map_name = "Test Map";
    legacy.start_ms = 1000;
    legacy.end_ms = 2000;
    legacy.duration_ms = 1000;
    legacy.thumbnail = "map/thumbnail.png";
    legacy.voice_synthesis = true;
    std::string error;
    REQUIRE(recording::write_manifest(directory, legacy, error));
    REQUIRE(error.empty());

    REQUIRE_FALSE(engine::platform::file::exists(
        engine::platform::file::join(directory, recording::done_name)));

    recording::recover_recordings(root);
    recording::manifest repaired;
    REQUIRE(recording::read_manifest(directory, repaired, error));
    REQUIRE(error.empty());
    REQUIRE(repaired.format_version == legacy.format_version);
    REQUIRE(repaired.protocol_version == legacy.protocol_version);
    REQUIRE(repaired.recovered);
    recording::replay_source source;
    REQUIRE(recording::load_replay_source(directory, source, error));
    REQUIRE(error.empty());
    REQUIRE(source.map.scenes.size() == 2);
    std::vector<std::uint32_t> utterances;

    for (const recording::event &value : source.events) {
        if (value.kind == recording::event_kind::Chat) {
            utterances.push_back(value.chat.utterance);
        }
    }

    REQUIRE(utterances == std::vector<std::uint32_t>{1, 2});
    manotete::tests::remove_temp_dir(root);
}
