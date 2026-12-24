#ifndef MANOTETE_GAME_UI_PLAY_STAGE_H
#define MANOTETE_GAME_UI_PLAY_STAGE_H
#include <array>
#include <optional>
#include <string>
#include <unordered_map>

#include "manotete/game/ui/play_view.h"

namespace manotete::game::ui {
class play_stage {
  public:
    play_stage();
    ~play_stage();
    play_stage(const play_stage &) = delete;
    play_stage &operator=(const play_stage &) = delete;
    play_stage(play_stage &&) = delete;
    play_stage &operator=(play_stage &&) = delete;

    void advance_script_actors(float dt);
    void retire_script_stage();

    std::string &background_src();
    [[nodiscard]] const std::string &background_src() const;
    std::string &script_background_src();
    [[nodiscard]] const std::string &script_background_src() const;
    std::unordered_map<std::uint32_t, std::array<stage_image, 2>> &sprites();

    [[nodiscard]] const std::unordered_map<std::uint32_t,
                                           std::array<stage_image, 2>> &
    sprites() const;

    play_stage_snapshot &stage_snapshot();
    [[nodiscard]] const play_stage_snapshot &stage_snapshot() const;
    std::unordered_map<std::uint32_t, stage_image> &portraits();

    [[nodiscard]] const std::unordered_map<std::uint32_t, stage_image> &
    portraits() const;

    play_scene_transition &transition();
    [[nodiscard]] const play_scene_transition &transition() const;
    std::array<play_script_actor, net::max_script_actors> &script_actors();

    [[nodiscard]] const std::array<play_script_actor, net::max_script_actors> &
    script_actors() const;

    std::optional<int> &stage_scene();
    [[nodiscard]] const std::optional<int> &stage_scene() const;
    stage_image &background();
    [[nodiscard]] const stage_image &background() const;
    stage_image &script_background();
    [[nodiscard]] const stage_image &script_background() const;
    hud_metrics &hud();
    [[nodiscard]] const hud_metrics &hud() const;
    bool &hud_measured();
    [[nodiscard]] const bool &hud_measured() const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_PLAY_STAGE_H
