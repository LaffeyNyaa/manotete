#include "manotete/game/play/replay_driver.h"

namespace manotete::game::play {
bool replay_driver::observer_mode() const { return true; }

bool replay_driver::can_speak() const { return false; }

std::uint32_t
replay_driver::cooldown_remaining([[maybe_unused]] std::uint64_t now_ms) const {
    return 0;
}

void replay_driver::submit_chat([[maybe_unused]] std::string_view text,
                                [[maybe_unused]] data::tts_tone tone) {}

void replay_driver::submit_move([[maybe_unused]] int scene) {}

void replay_driver::submit_stand([[maybe_unused]] std::uint32_t target) {}

void replay_driver::submit_expression([[maybe_unused]] std::uint32_t index) {}

void replay_driver::submit_teleport([[maybe_unused]] std::uint32_t target) {}

bool replay_driver::admin_available() const { return false; }

void replay_driver::submit_admin_login(
    [[maybe_unused]] std::string_view password) {}

void replay_driver::submit_kick([[maybe_unused]] std::uint32_t target) {}

bool replay_driver::history_voice_available(
    [[maybe_unused]] std::uint32_t utterance) const {
    return false;
}

void replay_driver::play_history_voice(
    [[maybe_unused]] std::uint32_t utterance) {}

void replay_driver::stop_history_voice() {}

bool replay_driver::history_voice_playing() const { return false; }

std::string replay_driver::item_image_path(
    [[maybe_unused]] const std::array<std::uint8_t, item::hash_size> &hash)
    const {
    return {};
}

room_driver *replay_driver::as_room_driver() { return nullptr; }

const room_driver *replay_driver::as_room_driver() const { return nullptr; }
} // namespace manotete::game::play
