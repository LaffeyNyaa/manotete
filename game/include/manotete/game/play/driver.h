#ifndef MANOTETE_GAME_PLAY_DRIVER_H
#define MANOTETE_GAME_PLAY_DRIVER_H

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/game/data/tone.h"

namespace manotete::game::net {
struct playable_role;
} // namespace manotete::game::net

namespace manotete::game::play {
/// The local playback of one history utterance, so the panel's button beside
/// that utterance can read its state; the live session and the replay share the
/// shape so the button behaves the same for both.
struct history_voice_playback {
    /// The utterance now sounding or still being decoded; zero while idle.
    std::uint32_t utterance = 0;

    /// Monotonic tick at which the sounding clip ends; zero while a replay
    /// still waits for its decode.
    std::uint64_t end_ms = 0;

    /// True while a clip sounds or a replay decode is still on a worker.
    bool playing = false;

    /// True while this utterance is still being decoded on a worker.
    bool loading = false;

    /// A distinct engine owner token, so a history clip never mixes with the
    /// room's spatial voices or with a replay timeline's own voices.
    struct token {
    } owner;
};

/// One script the play-script window lists: a room script together with how far
/// its assets reached every player, or a local snapshot still being uploaded.
struct script_entry {
    std::string name;
    std::uint32_t scenes = 0;
    std::uint32_t lines = 0;

    /// Whether the room holds this script; only an added one can play.
    bool added = false;

    /// Whether the snapshot is still being built or published and cannot play
    /// yet.
    bool uploading = false;

    /// Whether every asset the script references is catalogued and available.
    bool published = false;

    /// Whether every player in the room already downloaded all of it.
    bool synced = false;
};

/// One page request of a computer player's conversation: whose history it is
/// and which ordinal to page from. The pair is a struct so the two ids can
/// never be passed in each other's place.
struct bot_history_ref {
    /// The computer player whose conversation the page belongs to.
    std::uint32_t player_id = 0;

    /// The newest ordinal the caller already read, or the no-ordinal sentinel
    /// when it wants the current page.
    std::uint32_t ordinal = 0;
};

/// The actions the play screen asks from whatever currently drives it: a live
/// network session or a recording playback. Keeping these behind one interface
/// is what lets both feed the same screen.
struct driver {
    driver() = default;
    virtual ~driver() = default;
    driver(const driver &) = delete;
    driver &operator=(const driver &) = delete;
    driver(driver &&) = delete;
    driver &operator=(driver &&) = delete;

    /// The local player watches without playing a character.
    [[nodiscard]] virtual bool observer_mode() const = 0;

    [[nodiscard]] virtual bool can_speak() const = 0;

    [[nodiscard]] virtual std::uint32_t
    cooldown_remaining(std::uint64_t now_ms) const = 0;

    /// Speaks one line with the expressive delivery the player picked; a driver
    /// that cannot synthesize speech, such as a replay, ignores the tone.
    virtual void submit_chat(std::string_view text, data::tts_tone tone) = 0;

    /// Speaks one preset of the local player's current character; a driver
    /// that cannot send room messages, such as a replay, does nothing.
    virtual void submit_preset(std::size_t index) { (void)index; }

    virtual void submit_move(int scene) = 0;
    virtual void submit_stand(std::uint32_t target) = 0;
    virtual void submit_expression(std::uint32_t index) = 0;

    /// Moves the observer's listener to the scene of one room presence.
    virtual void submit_teleport(std::uint32_t target) = 0;

    /// Whether the driver supports the server panel's admin controls.
    [[nodiscard]] virtual bool admin_available() const = 0;

    virtual void submit_admin_login(std::string_view password) = 0;
    virtual void submit_kick(std::uint32_t target) = 0;

    /// Sends one room-wide announcement as the logged-in admin; a driver that
    /// has no room to announce to, such as a replay, ignores it.
    virtual void submit_broadcast(std::string_view text) { (void)text; }

    /// Whether the room runs computer players, so the admin panel offers
    /// their window; a driver without a live room reports false.
    [[nodiscard]] virtual bool bots_available() const { return false; }

    /// Asks the room to push its computer players and their conversations; a
    /// driver without a live room ignores it.
    virtual void request_bot_list() {}

    /// Adds one computer player from the character the role names; a driver
    /// without a live room, such as a replay, ignores it.
    virtual void submit_bot_add(const net::playable_role &role) { (void)role; }

    /// Asks the room for one older page of a computer player's conversation;
    /// a driver without a live room ignores it.
    virtual void request_bot_history(const bot_history_ref &request) {
        (void)request;
    }

    /// Whether one history utterance still has playable audio here; a restored
    /// line carries no utterance id, so none of its utterances has any.
    [[nodiscard]] virtual bool
    history_voice_available(std::uint32_t utterance) const = 0;

    /// Sounds one history utterance, replacing the one this driver already
    /// plays.
    virtual void play_history_voice(std::uint32_t utterance) = 0;

    /// Stops the history utterance this driver started; the room's own voices
    /// keep sounding, because history playback owns its clips.
    virtual void stop_history_voice() = 0;

    /// True while a history utterance sounds or waits for its clip.
    [[nodiscard]] virtual bool history_voice_playing() const = 0;

    /// Whether this driver belongs to a live room session, the only place the
    /// play-script window exists; a replay reports false.
    [[nodiscard]] virtual bool script_available() const { return false; }

    /// Every script of this machine's own library, so any admin may add one
    /// without reading the host's library.
    [[nodiscard]] virtual std::vector<std::string> script_library() const {
        return {};
    }

    /// The scripts the room holds, with what their sync reached so far, plus
    /// the local uploads the room has not confirmed yet.
    [[nodiscard]] virtual std::vector<script_entry> script_added() const {
        return {};
    }

    /// The room map's scene names, which the teleport dropdown offers.
    [[nodiscard]] virtual std::vector<std::string>
    script_teleport_scenes() const {
        return {};
    }

    /// Whether a script plays right now, so the window offers Stop instead.
    [[nodiscard]] virtual bool script_playing() const { return false; }

    /// The script playing now, empty while none: the window marks its row and
    /// keeps Play for the other scripts ambiguous without it.
    [[nodiscard]] virtual std::string script_playing_name() const { return {}; }

    /// Packs one script of this machine's library into a room snapshot and
    /// adds it to the room.
    virtual void submit_script_add(std::string_view name) { (void)name; }

    /// Removes one added script and the assets only it referenced.
    virtual void submit_script_remove(std::string_view name) { (void)name; }

    /// Plays one added script to every player; `teleport_scene` is the room map
    /// scene everybody moves to when the script ends, empty for none.
    virtual void submit_script_play(std::string_view name,
                                    std::optional<int> teleport_scene) {
        (void)name;
        (void)teleport_scene;
    }

    /// Ends a running playback early, leaving everybody where the script left
    /// them.
    virtual void submit_script_stop() {}

    /// The generation of the newest non-fatal script outcome; the window
    /// compares it with the one it last showed before replacing its feedback.
    [[nodiscard]] virtual std::uint64_t script_feedback_generation() const {
        return 0;
    }

    /// The localized text of the newest non-fatal script outcome, empty before
    /// the first one. A refused action is shown here instead of closing the
    /// room through the shared error dialog.
    [[nodiscard]] virtual std::string script_feedback_text() const {
        return {};
    }
};
} // namespace manotete::game::play

#endif // MANOTETE_GAME_PLAY_DRIVER_H
