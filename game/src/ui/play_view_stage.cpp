#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

#include "manotete/engine/core/anim.h"
#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/game.h"
#include "manotete/game/play/presentation.h"
#include "manotete/game/play/room.h"
#include "manotete/game/play/rules.h"
#include "manotete/game/play/stage_motion.h"
#include "manotete/game/ui/editor_host.h"
#include "manotete/game/ui/play_bots_view.h"
#include "manotete/game/ui/play_history_view.h"
#include "manotete/game/ui/play_notices_view.h"
#include "manotete/game/ui/play_script_panel.h"
#include "manotete/game/ui/play_stage.h"
#include "manotete/game/ui/play_view.h"
#include "manotete/game/ui/stage_sprite_layout.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
struct play_view_local {
    static void draw_snapshot(core::game &game, frame &frame,
                              const play_stage_snapshot &snapshot,
                              float opacity);
};
} // namespace

namespace {
using engine::core::anim;
using engine::gpu::texture_id;
using engine::gpu::texture_none;
using engine::ui::image_style;
using play::stage_motion::scene_fade_seconds;
using play::stage_motion::sprite_minimum_opacity;
constexpr color sprite_tint{.r = 255, .g = 255, .b = 255, .a = 255};

/// An actor below this opacity has not appeared yet, so it snaps to its place
/// instead of sliding from wherever the previous line left it.
constexpr float script_actor_snap_opacity = 0.05F;

/// Frame-drawing and state-mutating helpers for the play view stage module.
struct play_view_stage_local {
    static void draw_sprite(frame &frame, const stage_image &image,
                            const sprite_paint &paint, bool humanoid);
};

void play_view_stage_local::draw_sprite(frame &frame, const stage_image &image,
                                        const sprite_paint &paint,
                                        bool humanoid) {
    const rect box = stage_sprite_box(
        frame.metrics().viewport(),
        {.center_x = paint.center_x, .aspect = image.width / image.height},
        humanoid);

    image_style style;
    style.tint = sprite_tint.scaled_alpha(paint.opacity);
    style.cover = false;

    frame.surfaces().draw().image(image.texture, box, style, 0.0F);
}

void play_view_local::draw_snapshot(core::game &game, frame &frame,
                                    const play_stage_snapshot &snapshot,
                                    float opacity) {
    frame.surfaces().draw().fill(frame.metrics().viewport(), play_stage_fill);

    stage_image background;

    if (game.editors_ui().resolve_stage_image(snapshot.background,
                                              background)) {
        stage_sprite_layout_helpers::draw_stage_background(
            &frame.surfaces().draw(), frame.metrics().viewport(), background);
    }

    for (const play_sprite_snapshot &sprite : snapshot.sprites) {
        stage_image image;

        if (game.editors_ui().resolve_stage_image(sprite.path, image)) {
            play_view_stage_local::draw_sprite(
                frame, image,
                {.center_x = sprite.x, .opacity = sprite.alpha * opacity},
                sprite.humanoid);
        }
    }
}
} // namespace

void play_view::draw_background(core::game &game, frame &frame,
                                const play::room &room,
                                std::optional<int> scene) {
    play_view &state = *this;
    frame.surfaces().draw().fill(frame.metrics().viewport(), play_stage_fill);

    const std::string_view path = room.scene_image(scene);

    if (path.empty()) {
        state.background() = {};
        return;
    }

    if (state.background_src() != path) {
        state.background_src().assign(path);
    }

    if (!game.editors_ui().resolve_stage_image(state.background_src(),
                                               state.background())) {
        return;
    }

    stage_sprite_layout_helpers::draw_stage_background(
        &frame.surfaces().draw(), frame.metrics().viewport(),
        state.background());
}

void play_view::draw_player(core::game &game, frame &frame,
                            const play::player &player, float opacity) {
    play_view &state = *this;
    std::array<stage_image, 2> &images = state.sprites()[player.info.id];

    const std::uint32_t current = play::current_expression(player);
    const std::uint32_t earlier = player.previous_expression.value_or(current);

    const bool current_ready = game.editors_ui().resolve_stage_image(
        play::expression_path(player, current), images.at(0));

    const bool has_previous =
        player.previous_expression.has_value() && player.expression_fade < 1.0F;

    if (has_previous) {
        game.editors_ui().resolve_stage_image(
            play::expression_path(player, earlier), images.at(1));
    }

    if (!current_ready && !has_previous) {
        return;
    }

    stage_sprite_layout_helpers::stage_sprite_change(
        &frame.surfaces().draw(), frame.metrics().viewport(),
        make_sprite_pair({
            .previous = has_previous ? &images.at(1) : nullptr,
            .current = &images.at(0),
            .paint = {.center_x = player.x, .opacity = player.alpha * opacity},
            .previous_humanoid = play::expression_humanoid(player, earlier),
            .current_humanoid = play::expression_humanoid(player, current),
            .fade = player.expression_fade,
        }));
}

/// Freezes the stage exactly as drawn, with the live scene and the fade opacity
/// of that frame, so the next scene change fades out what the player saw.
/// @param room Room state providing players, roles and history.
/// @param opacity Clamped fade opacity in 0 to 1.
/// @throws std::bad_alloc when allocating state or buffers.
void play_view::capture_stage(const play::room &room, float opacity) {
    play_view &state = *this;
    play_stage_snapshot &snapshot = state.stage_snapshot();

    snapshot.scene = play::current_scene(room);
    snapshot.background = state.background_src();

    std::size_t used = 0;

    for (const play::player &player : room.players) {
        if (player.info.in_game == 0 ||
            player.alpha <= sprite_minimum_opacity) {
            continue;
        }

        const std::uint32_t expression = play::current_expression(player);

        const std::string &path = play::expression_path(player, expression);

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
        sprite.humanoid = play::expression_humanoid(player, expression);

        ++used;
    }

    snapshot.sprites.resize(used);
}

/// Keeps the cast of the running script from line to line: an actor the next
/// line still stages keeps its image, position and opacity, so only an image
/// that really changed cross-fades instead of the whole cast fading in again
/// under the black fill.
/// @param game Game services supplying state, settings and engine handles.
/// @param line Zero-based line index.
/// @throws std::bad_alloc when drawing, formatting or allocating state.
void play_view::stage_script_actors(core::game &game,
                                    const play::script_line &line) {
    play_view &state = *this;

    const std::size_t members =
        std::min<std::size_t>(line.actors.size(), state.script_actors().size());

    for (std::size_t slot = 0; slot < state.script_actors().size(); ++slot) {
        play_script_actor &actor = state.script_actors().at(slot);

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

        // The script stores each actor's side, so the playback stands it where
        // the editor previewed it instead of following the card order.
        actor.target_x = play::standing_x({
            .members = members,
            .slot = play::script_actor_slot({
                .members = members,
                .position = static_cast<int>(staged.position),
            }),
        });

        // An actor that was still invisible snaps to its place, so a newcomer
        // fades in where the line stages it instead of sliding there.
        if (actor.alpha <= script_actor_snap_opacity) {
            actor.x = actor.target_x;
            actor.x_velocity = 0.0F;
        }

        game.editors_ui().resolve_stage_image(actor.sprite, actor.image);
    }
}

/// Draws the cast, blending an expression change pixel by pixel and sliding
/// each actor into the place the line before left it.
/// @param frame Current UI frame whose surface draws the widgets.
/// @throws std::bad_alloc when drawing, formatting or allocating state.
void play_view::draw_script_actors(frame &frame) {
    play_view &state = *this;

    for (const play_script_actor &actor : state.script_actors()) {
        const bool has_previous =
            actor.previous.has_value() && actor.expression_fade < 1.0F;

        const stage_image *earlier =
            has_previous ? &actor.previous.value() : nullptr;

        const bool previous_ready =
            earlier != nullptr && earlier->texture != texture_none &&
            earlier->width > 0.0F && earlier->height > 0.0F;

        const bool current_ready = actor.image.texture != texture_none &&
                                   actor.image.width > 0.0F &&
                                   actor.image.height > 0.0F;

        stage_sprite_pair sprites{
            .previous = previous_ready ? earlier->texture : texture_none,
            .current = current_ready ? actor.image.texture : texture_none,
            .previous_width = earlier != nullptr ? earlier->width : 0.0F,
            .previous_height = earlier != nullptr ? earlier->height : 0.0F,
            .current_width = actor.image.width,
            .current_height = actor.image.height,
            .paint = {.center_x = actor.x, .opacity = actor.alpha},
            .previous_humanoid = actor.previous_humanoid,
            .current_humanoid = actor.humanoid,
            .fade = actor.expression_fade,
        };

        stage_sprite_layout_helpers::stage_sprite_change(
            &frame.surfaces().draw(), frame.metrics().viewport(), sprites);
    }
}

/// Draws the stage a playing script asks for: its own background and up to
/// three staged actors, replacing the room's players for the whole playback so
/// every machine shows the same picture. The background stays opaque, because
/// a line that faded it in would flash the fill behind it on every line.
/// @param game Game services supplying state, settings and engine handles.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param room Room state providing players, roles and history.
/// @throws std::bad_alloc when drawing, formatting or allocating state.
void play_view::draw_script_stage(core::game &game, frame &frame,
                                  const play::room &room) {
    play_view &state = *this;
    frame.surfaces().draw().fill(frame.metrics().viewport(), play_stage_fill);

    const play::script_stage &script = room.script;

    if (state.script_background_src() != script.line.background) {
        state.script_background_src() = script.line.background;
        state.script_background() = {};
    }

    stage_image &background = state.script_background();

    if (game.editors_ui().resolve_stage_image(state.script_background_src(),
                                              background)) {
        stage_sprite_layout_helpers::draw_stage_background(
            &frame.surfaces().draw(), frame.metrics().viewport(), background);
    }

    state.stage_script_actors(game, script.line);
    state.update(frame.metrics().dt());
    state.draw_script_actors(frame);
}

/// Follows the local player's live scene so a move starts the fade at once.
/// @param game Game services supplying state, settings and engine handles.
/// @param frame Current UI frame whose surface draws the widgets.
/// @throws std::exception when a called operation fails or allocates.
void play_view::draw_play_stage(core::game &game, frame &frame) {
    play_view &state = *this;

    if (game.active_play_room() == nullptr) {
        return;
    }

    const play::room &room = *game.active_play_room();
    const std::optional<int> scene = play::current_scene(room);

    // A playback owns the stage: the room's players are hidden and a scene
    // switch the script makes is part of the script, not a walk to fade.
    if (room.script.active) {
        state.stage_scene() = scene;
        state.transition() = {};
        state.script_stage_live() = true;

        state.draw_script_stage(game, frame, room);

        return;
    }

    if (state.script_stage_live()) {
        state.stage().retire_script_stage();
        state.script_stage_live() = false;
    }

    if (!state.stage_scene().has_value()) {
        state.stage_scene() = scene;
    }

    if (scene != state.stage_scene()) {
        if (state.transition().phase == play_scene_fade::None) {
            state.transition().outgoing = std::move(state.stage_snapshot());
            state.transition().phase = play_scene_fade::In;
            state.transition().alpha = 0.0F;
        }

        state.stage_scene() = scene;
    }

    if (state.transition().phase == play_scene_fade::In) {
        play_view_local::draw_snapshot(game, frame, state.transition().outgoing,
                                       1.0F - state.transition().alpha);

        state.transition().alpha += frame.metrics().dt() / scene_fade_seconds;

        if (state.transition().alpha >= 1.0F) {
            state.transition().alpha = 1.0F;
            state.transition().phase = play_scene_fade::Out;
        }
    } else {
        state.draw_background(game, frame, room, scene);

        const float opacity = state.transition().phase == play_scene_fade::Out
                                  ? 1.0F - state.transition().alpha
                                  : 1.0F;

        for (const play::player &player : room.players) {
            if (player.info.in_game != 0 &&
                player.alpha > sprite_minimum_opacity) {
                state.draw_player(game, frame, player, opacity);
            }
        }

        state.capture_stage(room, opacity);

        if (state.transition().phase == play_scene_fade::Out) {
            state.transition().alpha -=
                frame.metrics().dt() / scene_fade_seconds;

            if (state.transition().alpha <= 0.0F) {
                state.transition().alpha = 0.0F;
                state.transition().phase = play_scene_fade::None;
            }
        }
    }

    if (state.transition().phase != play_scene_fade::None) {
        frame.surfaces().draw().fill(
            frame.metrics().viewport(),
            color{
                .r = 0,
                .g = 0,
                .b = 0,
                .a = static_cast<std::uint8_t>(
                    std::clamp(state.transition().alpha, 0.0F, 1.0F) * 255.0F),
            });
    }
}
} // namespace manotete::game::ui
