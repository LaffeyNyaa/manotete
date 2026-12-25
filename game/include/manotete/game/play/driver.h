#ifndef MANOTETE_GAME_PLAY_DRIVER_H
#define MANOTETE_GAME_PLAY_DRIVER_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/game/data/tone.h"
#include "manotete/game/item/item.h"

namespace manotete::game::net {
struct playable_role;
} // namespace manotete::game::net

namespace manotete::game::play {
struct room_driver;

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
/// is what lets both feed the same screen. Every method is pure virtual so a
/// missing implementation is a compile error instead of a silent no-op.
struct driver {
    driver() = default;
    virtual ~driver() = default;
    driver(const driver &) = delete;
    driver &operator=(const driver &) = delete;
    driver(driver &&) = delete;
    driver &operator=(driver &&) = delete;

    [[nodiscard]] virtual bool observer_mode() const = 0;

    [[nodiscard]] virtual bool can_speak() const = 0;

    [[nodiscard]] virtual std::uint32_t
    cooldown_remaining(std::uint64_t now_ms) const = 0;

    /// Speaks one line with the expressive delivery the player picked; a driver
    /// that cannot synthesize speech, such as a replay, ignores the tone.
    virtual void submit_chat(std::string_view text, data::tts_tone tone) = 0;

    virtual void submit_move(int scene) = 0;
    virtual void submit_stand(std::uint32_t target) = 0;
    virtual void submit_expression(std::uint32_t index) = 0;

    /// Moves the observer's listener to the scene of one room presence.
    virtual void submit_teleport(std::uint32_t target) = 0;

    /// Whether the driver supports the server panel's admin controls.
    [[nodiscard]] virtual bool admin_available() const = 0;

    virtual void submit_admin_login(std::string_view password) = 0;
    virtual void submit_kick(std::uint32_t target) = 0;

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

    /// The local file a shown item image resolves to, empty when this driver's
    /// source does not carry it. A live session reads its resource cache; a
    /// replay reads only the recording's own package.
    [[nodiscard]] virtual std::string item_image_path(
        const std::array<std::uint8_t, item::hash_size> &hash) const = 0;

    /// The single room-capability probe for the play screen. It replaces
    /// per-method capability queries and default no-ops; the game target builds
    /// without RTTI, so this takes the place of dynamic_cast to room_driver.
    [[nodiscard]] virtual room_driver *as_room_driver() = 0;

    [[nodiscard]] virtual const room_driver *as_room_driver() const = 0;
};
} // namespace manotete::game::play

#endif // MANOTETE_GAME_PLAY_DRIVER_H
