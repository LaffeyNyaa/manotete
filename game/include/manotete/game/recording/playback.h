#ifndef MANOTETE_GAME_RECORDING_PLAYBACK_H
#define MANOTETE_GAME_RECORDING_PLAYBACK_H

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/game/play/driver.h"
#include "manotete/game/play/room.h"

namespace manotete::game::core {
struct state;
}

namespace manotete::game::recording {
/// Plays one recording into the shared play screen as an observer. Loading,
/// seeking and voice decoding all run on background threads; the room shown to
/// the interface only swaps when the new state is ready.
class playback : public play::driver {
  public:
    enum class status : std::uint8_t { Loading = 0, Ready, Failed };

    /// Starts loading the recording; `update` collects the result.
    playback(core::state &game, std::string directory);

    ~playback() override;

    playback(const playback &) = delete;
    playback &operator=(const playback &) = delete;
    playback(playback &&) = delete;
    playback &operator=(playback &&) = delete;

    void update();

    [[nodiscard]] status state() const;
    [[nodiscard]] const std::string &error() const;

    /// The recording directory, so callers can protect it from pruning.
    [[nodiscard]] const std::string &directory() const;

    /// True while loading, seeking or decoding work is still in flight.
    [[nodiscard]] bool busy() const;

    /// The room state at the current playhead and camera scene.
    play::room &room();

    [[nodiscard]] double position() const;
    [[nodiscard]] double duration() const;

    /// Recording times of every utterance in journal order, so the menu
    /// backdrop can start three seconds before a randomly chosen one; empty
    /// when nobody spoke.
    [[nodiscard]] std::vector<std::uint64_t> utterance_times_ms() const;

    [[nodiscard]] bool paused() const;
    void set_paused(bool value);
    void toggle_paused();

    /// Jumps the playhead; the new state is prepared on a worker.
    void seek(double seconds);

    /// The scene the listener watches; switching it re-derives the visible
    /// state on a worker.
    [[nodiscard]] std::optional<int> camera_scene() const;

    void set_camera_scene(std::optional<int> scene);

    /// True while a recorded voice is audible at the camera's scene.
    [[nodiscard]] bool voice_active() const;

    /// Recording time of the utterance the dialog currently shows; zero while
    /// nothing was heard.
    [[nodiscard]] std::uint64_t dialog_time_ms() const;

    /// The manifest values shown in the window title bar.
    [[nodiscard]] const std::string &room_label() const;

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

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::recording

#endif // MANOTETE_GAME_RECORDING_PLAYBACK_H
