#include "manotete/game/ui/play_stage.h"

#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <unordered_map>

#include "manotete/engine/core/anim.h"
#include "manotete/game/play/stage_motion.h"
#include "manotete/game/ui/play_view.h"

namespace manotete::game::ui {
using engine::core::anim;
using play::stage_motion::sprite_minimum_opacity;

struct play_stage::impl {
    std::string background_src;
    std::string script_background_src;
    std::unordered_map<std::uint32_t, std::array<stage_image, 2>> sprites;
    play_stage_snapshot stage_snapshot;
    std::unordered_map<std::uint32_t, stage_image> portraits;
    play_scene_transition transition;
    std::array<play_script_actor, net::max_script_actors> script_actors{};
    std::optional<int> stage_scene;
    stage_image background;
    stage_image script_background;
    hud_metrics hud;
    bool hud_measured = false;
};

play_stage::play_stage() : impl_(std::make_unique<impl>()) {}

play_stage::~play_stage() = default;

std::string &play_stage::background_src() { return impl_->background_src; }

const std::string &play_stage::background_src() const {
    return impl_->background_src;
}

std::string &play_stage::script_background_src() {
    return impl_->script_background_src;
}

const std::string &play_stage::script_background_src() const {
    return impl_->script_background_src;
}

std::unordered_map<std::uint32_t, std::array<stage_image, 2>> &
play_stage::sprites() {
    return impl_->sprites;
}

const std::unordered_map<std::uint32_t, std::array<stage_image, 2>> &
play_stage::sprites() const {
    return impl_->sprites;
}

play_stage_snapshot &play_stage::stage_snapshot() {
    return impl_->stage_snapshot;
}

const play_stage_snapshot &play_stage::stage_snapshot() const {
    return impl_->stage_snapshot;
}

std::unordered_map<std::uint32_t, stage_image> &play_stage::portraits() {
    return impl_->portraits;
}

const std::unordered_map<std::uint32_t, stage_image> &
play_stage::portraits() const {
    return impl_->portraits;
}

play_scene_transition &play_stage::transition() { return impl_->transition; }

const play_scene_transition &play_stage::transition() const {
    return impl_->transition;
}

std::array<play_script_actor, net::max_script_actors> &
play_stage::script_actors() {
    return impl_->script_actors;
}

const std::array<play_script_actor, net::max_script_actors> &
play_stage::script_actors() const {
    return impl_->script_actors;
}

std::optional<int> &play_stage::stage_scene() { return impl_->stage_scene; }

const std::optional<int> &play_stage::stage_scene() const {
    return impl_->stage_scene;
}

stage_image &play_stage::background() { return impl_->background; }

const stage_image &play_stage::background() const { return impl_->background; }

stage_image &play_stage::script_background() {
    return impl_->script_background;
}

const stage_image &play_stage::script_background() const {
    return impl_->script_background;
}

hud_metrics &play_stage::hud() { return impl_->hud; }

const hud_metrics &play_stage::hud() const { return impl_->hud; }

bool &play_stage::hud_measured() { return impl_->hud_measured; }

const bool &play_stage::hud_measured() const { return impl_->hud_measured; }

void play_stage::advance_script_actors(float dt) {
    for (play_script_actor &actor : script_actors()) {
        if (actor.sprite.empty() && actor.alpha <= 0.0F &&
            !actor.previous.has_value()) {
            continue;
        }

        const float fade_step = dt * play::stage_motion::sprite_fade_rate;

        if (actor.alpha < actor.target_alpha) {
            actor.alpha = std::min(actor.target_alpha, actor.alpha + fade_step);
        } else {
            actor.alpha = std::max(actor.target_alpha, actor.alpha - fade_step);
        }

        actor.x = anim::spring_step(
            actor.x, actor.x_velocity, actor.target_x,
            {
                .delta_time = dt,
                .omega = play::stage_motion::sprite_slide_omega,
            });

        if (actor.previous.has_value()) {
            actor.expression_fade +=
                dt * play::stage_motion::sprite_expression_fade_rate;

            if (actor.expression_fade >= 1.0F) {
                actor.expression_fade = 1.0F;
                actor.previous.reset();
            }
        }

        if (actor.target_alpha <= 0.0F &&
            actor.alpha <= sprite_minimum_opacity) {
            actor = {};
        }
    }
}

void play_stage::retire_script_stage() {
    script_background() = {};
    script_background_src().clear();

    for (play_script_actor &actor : script_actors()) {
        actor = {};
    }
}
} // namespace manotete::game::ui
