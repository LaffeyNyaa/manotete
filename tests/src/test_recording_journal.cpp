#include <fstream>
#include <ios>
#include <string>
#include <string_view>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/data/package_shared.h"
#include "manotete/game/play/room.h"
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
namespace file = manotete::engine::platform::file;
namespace keys = manotete::engine::i18n::key;
namespace recording = manotete::game::recording;
namespace tests = manotete::tests;

class journal_fixture {
  public:
    static void append_text(const std::string &path, std::string_view text) {
        manotete::game::data::package_io::ensure_parent(path);

        std::ofstream stream(file::file_io::native_path(path),
                             static_cast<std::ios::openmode>(
                                 static_cast<unsigned>(std::ios::binary) |
                                 static_cast<unsigned>(std::ios::app)));

        REQUIRE(stream.is_open());
        stream << text;
    }
};
} // namespace

TEST_CASE("journal storage, definition round trips and names", "[recording]") {
    const tests::temp_dir directory;
    const std::string &root = directory.path();
    std::string error;

    SECTION("journals keep valid events and reject a broken line") {
        const std::string path =
            file::join({.directory = root, .name = recording::events_name});

        recording::event chat;
        chat.kind = recording::event_kind::Chat;
        chat.chat.text = "hello";
        recording::event voice;
        voice.kind = recording::event_kind::Voice;
        voice.voice.file = "v001.ogg";

        const std::vector<std::string> lines = {
            recording::encode_event(chat),
            recording::encode_event(voice),
            R"({"t":1500,"k":"futureKind"})",
        };

        REQUIRE(recording::journal_io::append_events(path, lines));
        std::vector<recording::event> events;
        REQUIRE(recording::journal_io::read_events(path, events, error));
        REQUIRE(events.size() == 3);
        REQUIRE(events.at(2).kind == recording::event_kind::Unknown);

        journal_fixture::append_text(
            path, "\n{\"t\":1700,\"k\":\"chat\",\"text\":\"torn");

        events.clear();
        REQUIRE(recording::journal_io::read_events(path, events, error));
        REQUIRE(events.size() == 3);
        journal_fixture::append_text(path, "\nnot an event\n");
        REQUIRE_FALSE(recording::journal_io::read_events(path, events, error));
        REQUIRE(error == tests::localized(keys::packageErrorFormat));
        chat.chat.utterance = 33;

        for (const recording::event &value : {chat, voice}) {
            recording::event decoded;

            REQUIRE(recording::event::decode(recording::encode_event(value),
                                             decoded));

            REQUIRE(decoded.kind == value.kind);
        }
    }

    SECTION("names sanitize and a claim takes the next counter") {
        REQUIRE(recording::recording_name(
                    {.room = "a<b>c:d\"e/f", .map = "  map  "}, 1700000000123)
                    .rfind("a_b_c_d_e_f-map-", 0) == 0);

        const tests::temp_dir names;

        REQUIRE(recording::numbered_recording_name("session", 1) == "session");

        REQUIRE(recording::claim_recording_directory(names.path(), "session") ==
                "session");

        REQUIRE(recording::claim_recording_directory(names.path(), "session") ==
                "session (2)");

        REQUIRE_FALSE(recording::hidden_entry("session"));
        REQUIRE(recording::hidden_entry(recording::trash_directory_name));

        const std::string trashed =
            recording::trash_entry_name({.name = "session", .token = "ab12"});

        REQUIRE(trashed == "session.ab12");
    }

    SECTION("a lock is believed fresh and released by its owner") {
        const recording::activity_clock clock{.now_ms = 1000000};

        REQUIRE(recording::activity_recent(clock, 990000));
        REQUIRE_FALSE(recording::activity_recent(clock, 970000));
        REQUIRE(recording::activity_recent(clock, 1050000));
        REQUIRE_FALSE(recording::activity_recent(clock, 1060001));

        recording::activity_claim claim =
            recording::take_activity_claim(root, 1000);

        const std::string lock = recording::entry_name(claim.lock_path);

        REQUIRE(lock.rfind(std::string(recording::lock_file_prefix), 0) == 0);

        REQUIRE_FALSE(recording::activity_ops::activity_beat_due(
            claim, 1000 + recording::lock_beat_ms - 1));

        REQUIRE(recording::activity_ops::activity_beat_due(
            claim, 1000 + recording::lock_beat_ms));

        REQUIRE_FALSE(recording::activity_ops::activity_beat_due(
            claim, 1000 + recording::lock_beat_ms));

        recording::write_activity_lock(claim);
        REQUIRE(recording::recording_locked(root));

        recording::drop_activity_lock(claim);
        REQUIRE_FALSE(recording::recording_locked(root));
    }

    SECTION("definitions round trip and reject damage") {
        manotete::game::play::expression smile;
        smile.rel = "characters/character_001/smile.webp";
        recording::character_definition alice;
        alice.expressions = {smile};

        REQUIRE(recording::definition::append_character_definition(root, alice,
                                                                   error));

        std::vector<recording::character_definition> characters;

        REQUIRE(recording::definition::read_character_definitions(
            root, characters, error));

        REQUIRE(characters.at(0).expressions.at(0).rel == smile.rel);

        journal_fixture::append_text(
            file::join({.directory = root, .name = "characters.jsonl"}),
            R"({"id":"torn)");

        characters.clear();

        REQUIRE(recording::definition::read_character_definitions(
            root, characters, error));

        REQUIRE(characters.size() == 1);
    }
}
