#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/game/data/tone.h"
#include "manotete/game/play/driver.h"

namespace manotete::game::net {
struct playable_role;
struct session;
} // namespace manotete::game::net

namespace manotete::game::play {

/** Presents a live session to the play screen as its driver. The screen never
    builds a network message itself: the admin packets it asks for go through
    this adapter, which knows the session behind them. */
class net_driver : public driver {
  public:
    explicit net_driver(net::session &session);
    ~net_driver() override;

    net_driver(const net_driver &) = delete;
    net_driver &operator=(const net_driver &) = delete;

    /** The session this driver speaks for, so its owner can rebuild the
        adapter when the room is replaced. */
    net::session &session() const;

    bool observer_mode() const override;
    bool can_speak() const override;
    std::uint32_t cooldown_remaining(std::uint64_t now_ms) const override;
    void submit_chat(std::string_view text, data::tts_tone tone) override;
    void submit_preset(std::size_t index) override;
    void submit_move(int scene) override;
    void submit_stand(std::uint32_t target) override;
    void submit_expression(std::uint32_t index) override;
    void submit_teleport(std::uint32_t target) override;
    bool admin_available() const override;
    void submit_admin_login(std::string_view password) override;
    void submit_kick(std::uint32_t target) override;
    void submit_broadcast(std::string_view text) override;
    bool bots_available() const override;
    void request_bot_list() override;
    void submit_bot_add(const net::playable_role &role) override;

    void request_bot_history(std::uint32_t player_id,
                             std::uint32_t ordinal) override;

    bool history_voice_available(std::uint32_t utterance) const override;
    void play_history_voice(std::uint32_t utterance) override;
    void stop_history_voice() override;
    bool history_voice_playing() const override;

    bool script_available() const override;
    std::vector<std::string> script_library() const override;
    std::vector<script_entry> script_added() const override;
    std::vector<std::string> script_teleport_scenes() const override;
    bool script_playing() const override;
    std::string script_playing_name() const override;
    void submit_script_add(std::string_view name) override;
    void submit_script_remove(std::string_view name) override;
    void submit_script_play(std::string_view name, int teleport_scene) override;
    void submit_script_stop() override;

  private:
    struct impl;

    std::unique_ptr<impl> impl_;
};

} // namespace manotete::game::play
