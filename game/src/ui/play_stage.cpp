#include "mano/game/ui/screens.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>

#include "mano/engine/gpu/renderer.h"
#include "mano/engine/ui/theme.h"
#include "mano/engine/ui/types.h"

#include "mano/game/assets/cache.h"
#include "mano/game/core/state.h"
#include "mano/game/play/presentation.h"
#include "mano/game/play/rules.h"
#include "mano/game/play/stage_motion.h"
#include "mano/game/ui/play_shared.h"
#include "mano/game/ui/state.h"

namespace mano::game::ui {

namespace {

using engine::gpu::texture_id;
using engine::gpu::texture_none;
using engine::ui::image_style;

using play::stage_motion::scene_fade_seconds;
using play::stage_motion::sprite_minimum_opacity;
using play::stage_motion::sprite_scale;
using play::stage_motion::sprite_top_gap;

constexpr color sprite_tint{255, 255, 255, 255};

/** Resolves the image into `image`, asking the GPU for its size only when the
    texture changed; reports whether the image can be drawn. */
bool resolve_stage_image(core::state &game, const std::string &path,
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
        return image.width > 0.0f && image.height > 0.0f;
    }

    const std::pair<int, int> size = game.gpu->texture_size(texture);

    if (size.first <= 0 || size.second <= 0) {
        image = {};
        return false;
    }

    image = {texture, static_cast<float>(size.first),
             static_cast<float>(size.second)};

    return true;
}

void draw_background(core::state &game, frame_state &frame, play_state &state,
                     const play::room &room, int scene) {
    frame.draw->fill(frame.viewport, play_stage_fill);

    const char *path = room.scene_image(scene);

    if (path == nullptr) {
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

void draw_sprite(frame_state &frame, const stage_image &image, float x,
                 float opacity) {
    const float height = frame.viewport.h * sprite_scale;
    const float width = height * image.width / image.height;

    const rect box{frame.viewport.w * x - width * 0.5f,
                   frame.viewport.h * sprite_top_gap, width, height};

    image_style style;
    style.tint = sprite_tint.scaled_alpha(opacity);
    style.cover = false;

    frame.draw->image(image.texture, box, style, 0.0f);
}

void draw_player(core::state &game, frame_state &frame, play_state &state,
                 const play::player &player, float opacity) {
    std::array<stage_image, 2> &images = state.sprites[player.info.id];

    const bool current_ready = resolve_stage_image(
        game, play::expression_path(player, play::current_expression(player)),
        images[0]);

    const bool has_previous =
        player.previous_valid && player.expression_fade < 1.0f;

    const float current_opacity =
        (has_previous ? player.alpha * player.expression_fade : player.alpha) *
        opacity;

    const bool show_current =
        current_ready && current_opacity > sprite_minimum_opacity;

    if (has_previous) {
        const bool previous_ready = resolve_stage_image(
            game, play::expression_path(player, player.previous_expression),
            images[1]);

        const float previous_opacity =
            (show_current ? player.alpha
                          : player.alpha * (1.0f - player.expression_fade)) *
            opacity;

        if (previous_ready && previous_opacity > sprite_minimum_opacity) {
            draw_sprite(frame, images[1], player.x, previous_opacity);
        }
    }

    if (show_current) {
        draw_sprite(frame, images[0], player.x, current_opacity);
    }
}

/** Freezes the stage exactly as drawn, with the live scene and the fade opacity
    of that frame, so the next scene change fades out what the player saw. */
void capture_stage(play_state &state, const play::room &room, int scene,
                   float opacity) {
    play_stage_snapshot &snapshot = state.stage_snapshot;

    snapshot.scene = scene;
    snapshot.background = state.background_src;

    std::size_t used = 0;

    for (const play::player &player : room.players) {
        if (player.info.scene != snapshot.scene || player.info.in_game == 0 ||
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

        play_sprite_snapshot &sprite = snapshot.sprites[used];

        sprite.path = path;
        sprite.x = player.x;
        sprite.alpha = player.alpha * opacity;

        ++used;
    }

    snapshot.sprites.resize(used);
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
            draw_sprite(frame, image, sprite.x, sprite.alpha * opacity);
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

    if (state.stage_scene < 0) {
        state.stage_scene = scene;
    }

    if (scene != state.stage_scene) {
        if (state.transition.phase == play_scene_fade::None) {
            state.transition.outgoing = std::move(state.stage_snapshot);
            state.transition.phase = play_scene_fade::In;
            state.transition.alpha = 0.0f;
        }

        state.stage_scene = scene;
    }

    if (state.transition.phase == play_scene_fade::In) {
        draw_snapshot(game, frame, state.transition.outgoing,
                      1.0f - state.transition.alpha);

        state.transition.alpha += frame.dt / scene_fade_seconds;

        if (state.transition.alpha >= 1.0f) {
            state.transition.alpha = 1.0f;
            state.transition.phase = play_scene_fade::Out;
        }
    } else {
        draw_background(game, frame, state, room, scene);

        const float opacity = state.transition.phase == play_scene_fade::Out
                                  ? 1.0f - state.transition.alpha
                                  : 1.0f;

        for (const play::player &player : room.players) {
            if (player.info.scene == scene && player.info.in_game != 0 &&
                player.alpha > sprite_minimum_opacity) {
                draw_player(game, frame, state, player, opacity);
            }
        }

        capture_stage(state, room, scene, opacity);

        if (state.transition.phase == play_scene_fade::Out) {
            state.transition.alpha -= frame.dt / scene_fade_seconds;

            if (state.transition.alpha <= 0.0f) {
                state.transition.alpha = 0.0f;
                state.transition.phase = play_scene_fade::None;
            }
        }
    }

    if (state.transition.phase != play_scene_fade::None) {
        frame.draw->fill(
            frame.viewport,
            color{
                0, 0, 0,
                static_cast<std::uint8_t>(
                    std::clamp(state.transition.alpha, 0.0f, 1.0f) * 255.0f)});
    }
}

} // namespace mano::game::ui
