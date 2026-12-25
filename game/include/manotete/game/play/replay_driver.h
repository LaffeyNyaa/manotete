#ifndef MANOTETE_GAME_PLAY_REPLAY_DRIVER_H
#define MANOTETE_GAME_PLAY_REPLAY_DRIVER_H

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

#include "manotete/game/data/tone.h"
#include "manotete/game/item/item.h"
#include "manotete/game/play/driver.h"

namespace manotete::game::play {
/// A driver for recording playback: there is no room to administer, so the
/// room-only capabilities are absent and the actions are explicit no-ops.
/// Recording playback can still override the actions that move its camera or
/// replay a history utterance.
class replay_driver : public driver {
  public:
    replay_driver() = default;
    ~replay_driver() override = default;
    replay_driver(const replay_driver &) = delete;
    replay_driver &operator=(const replay_driver &) = delete;
    replay_driver(replay_driver &&) = delete;
    replay_driver &operator=(replay_driver &&) = delete;

    [[nodiscard]] bool observer_mode() const override;
    [[nodiscard]] bool can_speak() const override;

    [[nodiscard]] std::uint32_t
    cooldown_remaining(std::uint64_t now_ms) const override;

    void submit_chat(std::string_view text, data::tts_tone tone) override;
    void submit_move(int scene) override;
    void submit_stand(std::uint32_t target) override;
    void submit_expression(std::uint32_t index) override;
    void submit_teleport(std::uint32_t target) override;

    [[nodiscard]] bool admin_available() const override;
    void submit_admin_login(std::string_view password) override;
    void submit_kick(std::uint32_t target) override;

    [[nodiscard]] bool
    history_voice_available(std::uint32_t utterance) const override;

    void play_history_voice(std::uint32_t utterance) override;
    void stop_history_voice() override;
    [[nodiscard]] bool history_voice_playing() const override;

    [[nodiscard]] std::string item_image_path(
        const std::array<std::uint8_t, item::hash_size> &hash) const override;

    [[nodiscard]] room_driver *as_room_driver() override;
    [[nodiscard]] const room_driver *as_room_driver() const override;
};
} // namespace manotete::game::play

#endif // MANOTETE_GAME_PLAY_REPLAY_DRIVER_H
