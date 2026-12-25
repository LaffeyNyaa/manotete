#ifndef MANOTETE_GAME_PLAY_NET_DRIVER_H
#define MANOTETE_GAME_PLAY_NET_DRIVER_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/game/data/tone.h"
#include "manotete/game/play/room_driver.h"

namespace manotete::game::net {
struct playable_role;
class session;
} // namespace manotete::game::net

namespace manotete::game::play {
/// Presents a live session to the play screen as its driver. The screen never
/// builds a network message itself: the admin packets it asks for go through
/// this adapter, which knows the session behind them.
class net_driver : public room_driver {
  public:
    explicit net_driver(net::session &session);
    ~net_driver() override;

    net_driver(const net_driver &) = delete;
    net_driver &operator=(const net_driver &) = delete;
    net_driver(net_driver &&) = delete;
    net_driver &operator=(net_driver &&) = delete;

    /// The session this driver speaks for, so its owner can rebuild the
    /// adapter when the room is replaced.
    [[nodiscard]] net::session &session() const;

    [[nodiscard]] bool observer_mode() const override;
    [[nodiscard]] bool can_speak() const override;

    [[nodiscard]] std::uint32_t
    cooldown_remaining(std::uint64_t now_ms) const override;

    void submit_chat(std::string_view text, data::tts_tone tone) override;
    void submit_preset(std::size_t index) override;
    void submit_move(int scene) override;
    void submit_stand(std::uint32_t target) override;
    void submit_expression(std::uint32_t index) override;
    void submit_teleport(std::uint32_t target) override;
    [[nodiscard]] bool admin_available() const override;
    void submit_admin_login(std::string_view password) override;
    void submit_kick(std::uint32_t target) override;
    void submit_broadcast(std::string_view text) override;
    [[nodiscard]] bool bots_available() const override;
    void request_bot_list() override;
    void submit_bot_add(const net::playable_role &role) override;

    void request_bot_history(const bot_history_ref &request) override;

    [[nodiscard]] bool
    history_voice_available(std::uint32_t utterance) const override;

    void play_history_voice(std::uint32_t utterance) override;
    void stop_history_voice() override;
    [[nodiscard]] bool history_voice_playing() const override;

    [[nodiscard]] bool script_available() const override;
    [[nodiscard]] std::vector<std::string> script_library() const override;
    [[nodiscard]] std::vector<script_entry> script_added() const override;

    [[nodiscard]] std::vector<std::string>
    script_teleport_scenes() const override;

    [[nodiscard]] bool script_playing() const override;
    [[nodiscard]] std::string script_playing_name() const override;
    void submit_script_add(std::string_view name) override;
    void submit_script_remove(std::string_view name) override;

    void submit_script_play(std::string_view name,
                            std::optional<int> teleport_scene) override;

    void submit_script_stop() override;

    [[nodiscard]] std::uint64_t script_feedback_generation() const override;
    [[nodiscard]] std::string script_feedback_text() const override;

    [[nodiscard]] const std::vector<item::definition> &items() const override;
    [[nodiscard]] bool can_use_items() const override;

    void submit_item_action(item::action_kind kind, std::uint32_t item,
                            std::uint32_t target) override;

    void submit_item_create(const item::definition &entry) override;
    void submit_item_update(const item::definition &entry) override;
    void submit_item_delete(std::uint32_t id) override;
    void submit_item_image(std::string_view source_path) override;

    [[nodiscard]] item::image_upload item_image_result() const override;
    [[nodiscard]] bool item_sync_pending() const override;
    [[nodiscard]] bool item_image_pending() const override;
    [[nodiscard]] item::admin_result item_result() const override;

    [[nodiscard]] std::string item_image_path(
        const std::array<std::uint8_t, item::hash_size> &hash) const override;

    [[nodiscard]] std::uint64_t item_feedback_generation() const override;
    [[nodiscard]] std::string item_feedback_text() const override;

  private:
    struct impl;

    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::play

#endif // MANOTETE_GAME_PLAY_NET_DRIVER_H
