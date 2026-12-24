#ifndef MANOTETE_GAME_PLAY_ROOM_DRIVER_H
#define MANOTETE_GAME_PLAY_ROOM_DRIVER_H

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/game/play/driver.h"

namespace manotete::game::net {
struct playable_role;
} // namespace manotete::game::net

namespace manotete::game::play {
/// The 18 room-only capabilities a live network session offers. A recording
/// playback has no room, so it stays a plain driver and fails the single
/// as_room_driver() probe instead of inheriting these methods.
struct room_driver : public driver {
    /// Speaks one preset of the local player's current character.
    virtual void submit_preset(std::size_t index) = 0;

    /// Sends one room-wide announcement as the logged-in admin.
    virtual void submit_broadcast(std::string_view text) = 0;

    /// Whether the room runs computer players, so the admin panel offers
    /// their window.
    [[nodiscard]] virtual bool bots_available() const = 0;

    /// Asks the room to push its computer players and their conversations.
    virtual void request_bot_list() = 0;

    /// Adds one computer player from the character the role names.
    virtual void submit_bot_add(const net::playable_role &role) = 0;

    /// Asks the room for one older page of a computer player's conversation.
    virtual void request_bot_history(const bot_history_ref &request) = 0;

    /// Whether this driver belongs to a live room session, the only place the
    /// play-script window exists.
    [[nodiscard]] virtual bool script_available() const = 0;

    /// Every script of this machine's own library, so any admin may add one
    /// without reading the host's library.
    [[nodiscard]] virtual std::vector<std::string> script_library() const = 0;

    /// The scripts the room holds, with what their sync reached so far, plus
    /// the local uploads the room has not confirmed yet.
    [[nodiscard]] virtual std::vector<script_entry> script_added() const = 0;

    /// The room map's scene names, which the teleport dropdown offers.
    [[nodiscard]] virtual std::vector<std::string>
    script_teleport_scenes() const = 0;

    /// Whether a script plays right now, so the window offers Stop instead.
    [[nodiscard]] virtual bool script_playing() const = 0;

    /// The script playing now, empty while none: the window marks its row and
    /// keeps Play for the other scripts ambiguous without it.
    [[nodiscard]] virtual std::string script_playing_name() const = 0;

    /// Packs one script of this machine's library into a room snapshot and
    /// adds it to the room.
    virtual void submit_script_add(std::string_view name) = 0;

    /// Removes one added script and the assets only it referenced.
    virtual void submit_script_remove(std::string_view name) = 0;

    /// Plays one added script to every player; `teleport_scene` is the room map
    /// scene everybody moves to when the script ends, empty for none.
    virtual void submit_script_play(std::string_view name,
                                    std::optional<int> teleport_scene) = 0;

    /// Ends a running playback early, leaving everybody where the script left
    /// them.
    virtual void submit_script_stop() = 0;

    /// The generation of the newest non-fatal script outcome; the window
    /// compares it with the one it last showed before replacing its feedback.
    [[nodiscard]] virtual std::uint64_t script_feedback_generation() const = 0;

    /// The localized text of the newest non-fatal script outcome, empty before
    /// the first one. A refused action is shown here instead of closing the
    /// room through the shared error dialog.
    [[nodiscard]] virtual std::string script_feedback_text() const = 0;

    [[nodiscard]] room_driver *as_room_driver() final { return this; }

    [[nodiscard]] const room_driver *as_room_driver() const final {
        return this;
    }
};
} // namespace manotete::game::play

#endif // MANOTETE_GAME_PLAY_ROOM_DRIVER_H
