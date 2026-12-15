#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "manotete/engine/core/anim.h"
#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/state.h"
#include "manotete/game/play/presentation.h"
#include "manotete/game/play/rules.h"
#include "manotete/game/play/stage_motion.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/screens.h"
#include "manotete/game/ui/stage_sprite_layout.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using engine::core::spring_step;
using engine::gpu::texture_id;
using engine::gpu::texture_none;
using engine::ui::image_style;

using play::stage_motion::scene_fade_seconds;
using play::stage_motion::sprite_minimum_opacity;

constexpr color sprite_tint{.r = 255, .g = 255, .b = 255, .a = 255};

/** An actor below this opacity has not appeared yet, so it snaps to its place
    instead of sliding from wherever the previous line left it. */
constexpr float script_actor_snap_opacity = 0.05F;

/** Resolves the image into `image`, asking the GPU for its size only when the
    texture changed; reports whether the image can be drawn. */
bool resolve_stage_image(core::state &game, std::string_view path,
                         stage_image &image) {
    if (path.empty() || game.assets == nullptr || game.gpu == nullptr) {
        image = {};
        return false;
    }

    const texture_id texture = game.assets->texture(path);

    if (texture == texture_none) {
        image = {};
        return false;
    }

    if (image.texture == texture) {
        return image.width > 0.0F && image.height > 0.0F;
    }

    const std::pair<int, int> size = game.gpu->texture_size(texture);

    if (size.first <= 0 || size.second <= 0) {
        image = {};
        return false;
    }

    image = {
        .texture = texture,
        .width = static_cast<float>(size.first),
        .height = static_cast<float>(size.second),
    };

    return true;
}

void draw_background(core::state &game, frame_state &frame, play_state &state,
                     const play::room &room, int scene) {
    frame.draw->fill(frame.viewport, play_stage_fill);

    const std::string_view path = room.scene_image(scene);

    if (path.empty()) {
        state.background = {};
        return;
    }

    if (state.background_src != path) {
        state.background_src.assign(path);
    }

    if (!resolve_stage_image(game, state.background_src, state.background)) {
        return;
    }

    image_style style;
    style.cover = true;

    frame.draw->image(state.background.texture, frame.viewport, style,
                      state.background.width / state.background.height);
}

void draw_sprite(frame_state &frame, const stage_image &image,
                 const sprite_paint &paint, bool humanoid) {
    const rect box = stage_sprite_box(
        frame.viewport,
        {.center_x = paint.center_x, .aspect = image.width / image.height},
        humanoid);

    image_style style;
    style.tint = sprite_tint.scaled_alpha(paint.opacity);
    style.cover = false;

    frame.draw->image(image.texture, box, style, 0.0F);
}

void draw_player(core::state &game, frame_state &frame, play_state &state,
                 const play::player &player, float opacity) {
    std::array<stage_image, 2> &images = state.sprites[player.info.id];

    const bool current_ready = resolve_stage_image(
        game, play::expression_path(player, play::current_expression(player)),
        images.at(0));

    const bool has_previous =
        player.previous_expression.has_value() && player.expression_fade < 1.0F;

    const float current_opacity =
        (has_previous ? player.alpha * player.expression_fade : player.alpha) *
        opacity;

    const bool show_current =
        current_ready && current_opacity > sprite_minimum_opacity;

    if (has_previous) {
        const std::uint32_t earlier = player.previous_expression.value();

        const bool previous_ready = resolve_stage_image(
            game, play::expression_path(player, earlier), images.at(1));

        const float previous_opacity =
            (show_current ? player.alpha
                          : player.alpha * (1.0F - player.expression_fade)) *
            opacity;

        if (previous_ready && previous_opacity > sprite_minimum_opacity) {
            draw_sprite(frame, images.at(1),
                        {.center_x = player.x, .opacity = previous_opacity},
                        player.character.humanoid);
        }
    }

    if (show_current) {
        draw_sprite(frame, images.at(0),
                    {.center_x = player.x, .opacity = current_opacity},
                    player.character.humanoid);
    }
}

/** Freezes the stage exactly as drawn, with the live scene and the fade opacity
    of that frame, so the next scene change fades out what the player saw. */
void capture_stage(play_state &state, const play::room &room, float opacity) {
    play_stage_snapshot &snapshot = state.stage_snapshot;

    snapshot.scene = play::current_scene(room);
    snapshot.background = state.background_src;

    std::size_t used = 0;

    for (const play::player &player : room.players) {
        if (player.info.in_game == 0 ||
            player.alpha <= sprite_minimum_opacity) {
            continue;
        }

        const std::string &path =
            play::expression_path(player, play::current_expression(player));

        if (path.empty()) {
            continue;
        }

        if (used == snapshot.sprites.size()) {
            snapshot.sprites.emplace_back();
        }

        play_sprite_snapshot &sprite = snapshot.sprites.at(used);

        sprite.path = path;
        sprite.x = player.x;
        sprite.alpha = player.alpha * opacity;
        sprite.humanoid = player.character.humanoid;

        ++used;
    }

    snapshot.sprites.resize(used);
}

/** Keeps the cast of the running script from line to line: an actor the next
    line still stages keeps its image, position and opacity, so only an image
    that really changed cross-fades instead of the whole cast fading in again
    under the black fill. */
void stage_script_actors(core::state &game, play_state &state,
                         const play::script_line &line) {
    const std::size_t members =
        std::min<std::size_t>(line.actors.size(), state.script_actors.size());

    for (std::size_t slot = 0; slot < state.script_actors.size(); ++slot) {
        play_script_actor &actor = state.script_actors.at(slot);

        if (slot >= members || line.actors.at(slot).sprite.empty()) {
            actor.target_alpha = 0.0F;
            continue;
        }

        const play::script_actor &staged = line.actors.at(slot);

        if (actor.sprite != staged.sprite) {
            if (!actor.sprite.empty() && actor.image.texture != texture_none) {
                actor.previous = actor.image;
                actor.previous_humanoid = actor.humanoid;
                actor.expression_fade = 0.0F;
            }

            actor.sprite = staged.sprite;
        }

        actor.humanoid = staged.humanoid;
        actor.target_alpha = 1.0F;

        /** The script stores each actor's side, so the playback stands it where
            the editor previewed it instead of following the card order. */
        actor.target_x = play::standing_x({
            .members = members,
            .slot = play::script_actor_slot({
                .members = members,
                .position = static_cast<int>(staged.position),
            }),
        });

        /** An actor that was still invisible snaps to its place, so a newcomer
            fades in where the line stages it instead of sliding there. */
        if (actor.alpha <= script_actor_snap_opacity) {
            actor.x = actor.target_x;
            actor.x_velocity = 0.0F;
        }

        resolve_stage_image(game, actor.sprite, actor.image);
    }
}

/** Advances the fades and the slide of the cast with the constants the editor
    preview uses, and empties an actor that has fully left so the next line
    stages it from the start. */
void advance_script_actors(play_state &state, float dt) {
    for (play_script_actor &actor : state.script_actors) {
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

        actor.x =
            spring_step(actor.x, actor.x_velocity, actor.target_x,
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

/** Draws the cast with the cross-fade and the slide it carries from the line
    before, the previous image first so a changed expression dissolves. */
void draw_script_actors(frame_state &frame, play_state &state) {
    for (const play_script_actor &actor : state.script_actors) {
        const bool current_ready = actor.image.texture != texture_none &&
                                   actor.image.width > 0.0F &&
                                   actor.image.height > 0.0F;

        const bool has_previous =
            actor.previous.has_value() && actor.expression_fade < 1.0F;

        const float current_opacity =
            (has_previous ? actor.alpha * actor.expression_fade : actor.alpha);

        const bool show_current =
            current_ready && current_opacity > sprite_minimum_opacity;

        if (has_previous) {
            const stage_image &previous = actor.previous.value();

            const bool previous_ready = previous.texture != texture_none &&
                                        previous.width > 0.0F &&
                                        previous.height > 0.0F;

            const float previous_opacity =
                actor.alpha *
                (show_current ? 1.0F - actor.expression_fade : 1.0F);

            if (previous_ready && previous_opacity > sprite_minimum_opacity) {
                draw_sprite(frame, previous,
                            {.center_x = actor.x, .opacity = previous_opacity},
                            actor.previous_humanoid);
            }
        }

        if (show_current) {
            draw_sprite(frame, actor.image,
                        {.center_x = actor.x, .opacity = current_opacity},
                        actor.humanoid);
        }
    }
}

/** Draws the stage a playing script asks for: its own background and up to
    three staged actors, replacing the room's players for the whole playback so
    every machine shows the same picture. The background stays opaque, because
    a line that faded it in would flash the fill behind it on every line. */
void draw_script_stage(core::state &game, frame_state &frame, play_state &state,
                       const play::room &room) {
    frame.draw->fill(frame.viewport, play_stage_fill);

    const play::script_stage &script = room.script;

    if (state.script_background_src != script.line.background) {
        state.script_background_src = script.line.background;
        state.script_background = {};
    }

    stage_image &background = state.script_background;

    if (resolve_stage_image(game, state.script_background_src, background)) {
        image_style style;
        style.cover = true;

        frame.draw->image(background.texture, frame.viewport, style,
                          background.width / background.height);
    }

    stage_script_actors(game, state, script.line);
    advance_script_actors(state, frame.dt);
    draw_script_actors(frame, state);
}

/** Drops the cast the playback left standing, so the next one starts from a
    blank stage instead of the one the previous script ended on. */
void retire_script_stage(play_state &state) {
    state.script_background = {};
    state.script_background_src.clear();

    for (play_script_actor &actor : state.script_actors) {
        actor = {};
    }
}

void draw_snapshot(core::state &game, frame_state &frame,
                   const play_stage_snapshot &snapshot, float opacity) {
    frame.draw->fill(frame.viewport, play_stage_fill);

    stage_image background;

    if (resolve_stage_image(game, snapshot.background, background)) {
        image_style style;
        style.cover = true;

        frame.draw->image(background.texture, frame.viewport, style,
                          background.width / background.height);
    }

    for (const play_sprite_snapshot &sprite : snapshot.sprites) {
        stage_image image;

        if (resolve_stage_image(game, sprite.path, image)) {
            draw_sprite(
                frame, image,
                {.center_x = sprite.x, .opacity = sprite.alpha * opacity},
                sprite.humanoid);
        }
    }
}
} // namespace

/** Follows the local player's live scene so a move starts the fade at once. */
void draw_play_stage(core::state &game, frame_state &frame, play_state &state) {
    if (core::active_play_room(game) == nullptr) {
        return;
    }

    const play::room &room = *core::active_play_room(game);
    const int scene = play::current_scene(room);

    /** A playback owns the stage: the room's players are hidden and a scene
        switch the script makes is part of the script, not a walk to fade. */
    if (room.script.active) {
        state.stage_scene = scene;
        state.transition = {};
        state.script_stage_live = true;

        draw_script_stage(game, frame, state, room);

        return;
    }

    if (state.script_stage_live) {
        retire_script_stage(state);
        state.script_stage_live = false;
    }

    if (state.stage_scene < 0) {
        state.stage_scene = scene;
    }

    if (scene != state.stage_scene) {
        if (state.transition.phase == play_scene_fade::None) {
            state.transition.outgoing = std::move(state.stage_snapshot);
            state.transition.phase = play_scene_fade::In;
            state.transition.alpha = 0.0F;
        }

        state.stage_scene = scene;
    }

    if (state.transition.phase == play_scene_fade::In) {
        draw_snapshot(game, frame, state.transition.outgoing,
                      1.0F - state.transition.alpha);

        state.transition.alpha += frame.dt / scene_fade_seconds;

        if (state.transition.alpha >= 1.0F) {
            state.transition.alpha = 1.0F;
            state.transition.phase = play_scene_fade::Out;
        }
    } else {
        draw_background(game, frame, state, room, scene);

        const float opacity = state.transition.phase == play_scene_fade::Out
                                  ? 1.0F - state.transition.alpha
                                  : 1.0F;

        for (const play::player &player : room.players) {
            if (player.info.in_game != 0 &&
                player.alpha > sprite_minimum_opacity) {
                draw_player(game, frame, state, player, opacity);
            }
        }

        capture_stage(state, room, opacity);

        if (state.transition.phase == play_scene_fade::Out) {
            state.transition.alpha -= frame.dt / scene_fade_seconds;

            if (state.transition.alpha <= 0.0F) {
                state.transition.alpha = 0.0F;
                state.transition.phase = play_scene_fade::None;
            }
        }
    }

    if (state.transition.phase != play_scene_fade::None) {
        frame.draw->fill(
            frame.viewport,
            color{
                .r = 0,
                .g = 0,
                .b = 0,
                .a = static_cast<std::uint8_t>(
                    std::clamp(state.transition.alpha, 0.0F, 1.0F) * 255.0F),
            });
    }
}
} // namespace manotete::game::ui
