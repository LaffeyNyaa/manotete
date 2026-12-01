#include "script_edit_stage.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "mano/engine/core/utf8.h"
#include "mano/engine/gpu/renderer.h"
#include "mano/engine/i18n/locale.h"
#include "mano/engine/ui/theme.h"

#include "mano/game/data/model.h"
#include "mano/game/data/script.h"
#include "mano/game/editor/editor.h"
#include "mano/game/play/rules.h"
#include "mano/game/ui/screen.h"
#include "mano/game/ui/state.h"
#include "mano/game/video/timeline.h"

#include "script_edit_dialogue.h"
#include "script_edit_document.h"
#include "script_edit_preview.h"
#include "script_edit_voice_preview.h"

namespace mano::game::ui::script_edit {

namespace {

using engine::ui::corners;
using engine::ui::text_align;

constexpr float sprite_scale = 1.8f;
constexpr float sprite_top_gap = 0.08f;
constexpr float sprite_minimum_opacity = 0.002f;
constexpr engine::ui::color sprite_tint{255, 255, 255, 255};

constexpr float stage_fade_in_seconds =
    static_cast<float>(video::export_scene_fade_in_seconds);

constexpr float stage_fade_out_seconds =
    static_cast<float>(video::export_scene_fade_out_seconds);

constexpr float preview_auto_delay =
    static_cast<float>(video::export_line_delay_seconds);

int pacing_frames(double seconds, int frame_rate) {
    return std::max(1, static_cast<int>(std::ceil(seconds * frame_rate)));
}

struct flat_line {
    std::size_t scene = 0;
    std::size_t line = 0;
};

std::vector<flat_line> flatten(const data::script_document &script) {
    std::vector<flat_line> result;

    for (std::size_t scene = 0; scene < script.scenes.size(); ++scene) {
        for (std::size_t line = 0; line < script.scenes[scene].lines.size();
             ++line) {
            result.push_back({scene, line});
        }
    }

    return result;
}

const data::character *find_character(core::state &game,
                                      const std::string &id) {
    for (const data::character &entry : game.data->characters()) {
        if (entry.id == id) {
            return &entry;
        }
    }

    return nullptr;
}

const data::expression *find_expression(core::state &game,
                                        const data::script_actor &actor) {
    const data::character *character = find_character(game, actor.character_id);

    if (character == nullptr) {
        return nullptr;
    }

    for (const data::expression &item : character->expressions) {
        if (item.name == actor.expression) {
            return &item;
        }
    }

    return character->expressions.empty() ? nullptr
                                          : &character->expressions.front();
}

const data::script_line *line_at(const data::script_document &script,
                                 std::size_t scene, std::size_t line) {
    if (scene >= script.scenes.size() ||
        line >= script.scenes[scene].lines.size()) {
        return nullptr;
    }

    return &script.scenes[scene].lines[line];
}

engine::gpu::texture_id resolve(core::state &game, const std::string &path) {
    if (path.empty()) {
        return engine::gpu::texture_none;
    }

    return editor::resolve_texture(game, path.c_str());
}

/** Draws the scene background of the preview, asking the GPU for the texture
    size again only when the shown image changes. */
void draw_background(core::state &game, frame_state &frame, script_state &state,
                     const std::string *path) {
    if (path == nullptr || path->empty()) {
        state.background_src.clear();
        state.background_texture = engine::gpu::texture_none;
        state.background_width = 0;
        state.background_height = 0;
        return;
    }

    if (state.background_src != *path) {
        state.background_src = *path;
        state.background_texture = engine::gpu::texture_none;
        state.background_width = 0;
        state.background_height = 0;
    }

    const engine::gpu::texture_id texture = resolve(game, *path);

    if (texture == engine::gpu::texture_none) {
        state.background_texture = engine::gpu::texture_none;
        state.background_width = 0;
        state.background_height = 0;
        return;
    }

    if (texture != state.background_texture) {
        const std::pair<int, int> size = game.gpu->texture_size(texture);

        if (size.first <= 0 || size.second <= 0) {
            state.background_texture = engine::gpu::texture_none;
            state.background_width = 0;
            state.background_height = 0;
            return;
        }

        state.background_texture = texture;
        state.background_width = size.first;
        state.background_height = size.second;
    }

    if (state.background_width <= 0 || state.background_height <= 0) {
        return;
    }

    engine::ui::image_style style;
    style.cover = true;

    frame.draw->image(texture, frame.viewport, style,
                      static_cast<float>(state.background_width) /
                          static_cast<float>(state.background_height));
}

/** One sprite the shown line asks for and where the editor places it. A
    target whose image is still decoding stays present but unresolved, so the
    previous image keeps showing until the new one can cross-fade in. */
struct stage_target {
    std::string character_id;
    std::size_t slot = 0;
    engine::gpu::texture_id texture = engine::gpu::texture_none;
    int width = 0;
    int height = 0;
    float center = 0.5f;
    bool resolved = false;
};

/** Left-to-right slot of an actor's chosen direction; a two-actor line has no
    center slot, so a stored center reads as its left side. */
std::size_t direction_slot(std::size_t members, int position) {
    position = std::clamp(position, 0, 2);

    if (members >= 3) {
        return position == 1 ? 0 : (position == 2 ? 2 : 1);
    }

    return position == 2 ? 1 : 0;
}

/** Collects the sprites of the shown line and resolves their textures and
    sizes; every actor entry keeps its own sprite, even when the same character
    appears more than once. An actor set to no character, or one whose character
    has no expressions, contributes no target, so its sprite fades out. */
std::vector<stage_target> collect_stage_targets(core::state &game,
                                                script_state &state,
                                                const data::script_line *line) {
    std::vector<stage_target> targets;

    if (line == nullptr) {
        return targets;
    }

    const std::size_t members = line->actors.size();

    for (std::size_t index = 0; index < line->actors.size(); ++index) {
        const data::script_actor &actor = line->actors[index];
        const data::expression *expression = find_expression(game, actor);

        if (expression == nullptr) {
            continue;
        }

        stage_target target;
        target.character_id = actor.character_id;
        target.slot = index;

        target.center =
            play::standing_x(members, direction_slot(members, actor.position));

        const engine::gpu::texture_id texture =
            resolve(game, expression->sprite);

        if (texture != engine::gpu::texture_none) {
            std::pair<int, int> &size = state.preview_sprite_sizes[texture];

            if (size.second <= 0) {
                size = game.gpu->texture_size(texture);
            }

            if (size.second > 0) {
                target.texture = texture;
                target.width = size.first;
                target.height = size.second;
                target.resolved = true;
            }
        }

        auto found = std::find_if(targets.begin(), targets.end(),
                                  [&target](const stage_target &item) {
                                      return item.slot == target.slot;
                                  });

        if (found != targets.end()) {
            *found = target;
        } else {
            targets.push_back(target);
        }
    }

    return targets;
}

/** Retargets the cached sprites to the shown set; a changed texture keeps the
    old image for a cross-fade, held fully opaque only when it is another
    expression of the same character, and a newcomer starts transparent on its
    target. */
void reconcile_stage_actors(std::vector<script_stage_actor> &actors,
                            const std::vector<stage_target> &targets) {
    for (const stage_target &target : targets) {
        auto found = std::find_if(actors.begin(), actors.end(),
                                  [&target](const script_stage_actor &item) {
                                      return item.slot == target.slot;
                                  });

        if (found == actors.end()) {
            if (!target.resolved) {
                continue;
            }

            script_stage_actor item;
            item.character_id = target.character_id;
            item.slot = target.slot;
            item.texture = target.texture;
            item.width = target.width;
            item.height = target.height;
            item.alpha = 0.0f;
            item.target_alpha = 1.0f;
            item.x = target.center;
            item.target_x = target.center;
            item.x_velocity = 0.0f;
            item.expression_fade = 1.0f;
            item.previous_valid = false;

            actors.push_back(std::move(item));

            continue;
        }

        if (target.resolved && found->texture != target.texture) {
            found->previous_texture = found->texture;
            found->previous_width = found->width;
            found->previous_height = found->height;
            found->previous_valid = true;

            found->previous_same_character =
                found->character_id == target.character_id;

            found->expression_fade = 0.0f;

            found->texture = target.texture;
            found->width = target.width;
            found->height = target.height;
            found->character_id = target.character_id;
        } else if (target.resolved) {
            found->character_id = target.character_id;
        }

        if (found->alpha <= 0.05f) {
            found->x = target.center;
            found->x_velocity = 0.0f;
        }

        found->target_x = target.center;
        found->target_alpha = 1.0f;
    }

    for (script_stage_actor &actor : actors) {
        const bool present = std::any_of(targets.begin(), targets.end(),
                                         [&actor](const stage_target &item) {
                                             return item.slot == actor.slot;
                                         });

        if (!present) {
            actor.target_alpha = 0.0f;
        }
    }
}

/** Advances alpha, the critically damped slide and the expression cross-fade
    with the played stage's exact timing. */
void advance_stage_actors(std::vector<script_stage_actor> &actors, float dt) {
    for (script_stage_actor &actor : actors) {
        const float alpha_step = dt * 6.0f;

        if (actor.alpha < actor.target_alpha) {
            actor.alpha =
                std::min(actor.target_alpha, actor.alpha + alpha_step);
        } else if (actor.alpha > actor.target_alpha) {
            actor.alpha =
                std::max(actor.target_alpha, actor.alpha - alpha_step);
        }

        constexpr float omega = 10.0f;

        const float offset = actor.x - actor.target_x;
        const float decay = std::exp(-omega * dt);

        const float impulse = (actor.x_velocity + omega * offset) * dt;

        actor.x = actor.target_x + (offset + impulse) * decay;
        actor.x_velocity = (actor.x_velocity - omega * impulse) * decay;

        if (std::fabs(actor.x - actor.target_x) < 0.0005f &&
            std::fabs(actor.x_velocity) < 0.005f) {
            actor.x = actor.target_x;
            actor.x_velocity = 0.0f;
        }

        if (actor.previous_valid) {
            actor.expression_fade += dt * 5.0f;

            if (actor.expression_fade >= 1.0f) {
                actor.expression_fade = 1.0f;
                actor.previous_valid = false;
            }
        }
    }

    std::erase_if(actors, [](const script_stage_actor &actor) {
        return actor.target_alpha <= 0.0f &&
               actor.alpha <= sprite_minimum_opacity;
    });
}

/** Draws one sprite at a fraction of the screen width, its width following the
    texture's aspect. */
void draw_stage_sprite(frame_state &frame, engine::gpu::texture_id texture,
                       int texture_width, int texture_height, float center,
                       float opacity) {
    const float sprite_height =
        static_cast<float>(frame.dp_height) * sprite_scale;

    const float sprite_width = sprite_height *
                               static_cast<float>(texture_width) /
                               static_cast<float>(texture_height);

    engine::ui::image_style style;
    style.tint = sprite_tint.scaled_alpha(opacity);
    style.cover = false;

    frame.draw->image(
        texture,

        {static_cast<float>(frame.dp_width) * center - sprite_width * 0.5f,
         static_cast<float>(frame.dp_height) * sprite_top_gap, sprite_width,
         sprite_height},

        style, 0.0f);
}

void draw_sprites(core::state &game, frame_state &frame, script_state &state,
                  const data::script_line *line, float opacity) {
    const std::vector<stage_target> targets =
        collect_stage_targets(game, state, line);

    reconcile_stage_actors(state.stage_actors, targets);
    advance_stage_actors(state.stage_actors, frame.dt);

    for (const script_stage_actor &actor : state.stage_actors) {
        const bool current_ready = actor.texture != engine::gpu::texture_none &&
                                   actor.width > 0 && actor.height > 0;

        const bool has_previous =
            actor.previous_valid && actor.expression_fade < 1.0f;

        const float current_opacity =
            (has_previous ? actor.alpha * actor.expression_fade : actor.alpha) *
            opacity;

        const bool show_current =
            current_ready && current_opacity > sprite_minimum_opacity;

        if (has_previous) {
            const bool previous_ready =
                actor.previous_texture != engine::gpu::texture_none &&
                actor.previous_width > 0 && actor.previous_height > 0;

            const float previous_opacity =
                actor.alpha *
                (actor.previous_same_character || !show_current
                     ? 1.0f
                     : 1.0f - actor.expression_fade) *
                opacity;

            if (previous_ready && previous_opacity > sprite_minimum_opacity) {
                draw_stage_sprite(frame, actor.previous_texture,
                                  actor.previous_width, actor.previous_height,
                                  actor.x, previous_opacity);
            }
        }

        if (show_current) {
            draw_stage_sprite(frame, actor.texture, actor.width, actor.height,
                              actor.x, current_opacity);
        }
    }
}

} // namespace

void draw_script_edit_stage(core::state &game) {
    if (game.script_view == nullptr) {
        return;
    }

    frame_state &frame = game.ui->frame();
    script_state &state = *game.script_view;
    data::script_document *script = current_script(game);

    if (script == nullptr) {
        return;
    }

    update_voice_preview(game, state, frame.dt);
    update_preview_black(game, state, frame.dt);

    const std::vector<flat_line> lines = flatten(*script);
    const data::map *map = bound_map(game);
    const bool preview = state.preview_active;

    std::size_t target_scene = state.scene_index;
    std::size_t target_line_index = state.line_index;
    const data::script_line *target_line = nullptr;

    if (preview && state.preview_line < state.preview_end &&
        state.preview_line < lines.size()) {
        target_scene = lines[state.preview_line].scene;
        target_line_index = lines[state.preview_line].line;
        target_line = line_at(*script, target_scene, target_line_index);
    } else if (!preview) {
        target_line = line_at(*script, target_scene, target_line_index);
    }

    const data::script_scene_entry *target_scene_entry =
        target_scene < script->scenes.size() ? &script->scenes[target_scene]
                                             : nullptr;

    const std::string *target_image = nullptr;

    if (target_scene_entry != nullptr && map != nullptr &&
        target_scene_entry->map_scene >= 0 &&
        static_cast<std::size_t>(target_scene_entry->map_scene) <
            map->scenes.size()) {
        target_image = &map->scenes[static_cast<std::size_t>(
                                        target_scene_entry->map_scene)]
                            .image;
    }

    const std::string target_background =
        target_image != nullptr ? *target_image : std::string();

    if (preview && state.preview_typer_line != state.preview_line) {
        state.preview_typer_line = state.preview_line;
        state.preview_typer_frames = 0;
        state.preview_delay_frames = 0;
        state.preview_voice_frames = 0;

        state.preview_typer.reset(
            target_line != nullptr
                ? engine::core::utf8_count(target_line->text.c_str())
                : 0);
    }

    bool scene_changed = false;

    if (state.stage_fade.phase == stage_fade_phase::None) {
        if (preview) {
            scene_changed = state.preview_shown_valid &&
                            target_scene != state.preview_shown_scene;
        } else {
            scene_changed = state.stage_initialized &&
                            (target_scene != state.stage_scene ||
                             target_background != state.stage_background);
        }
    }

    if (scene_changed) {
        if (preview) {
            start_stage_fade(
                state, state.preview_shown_scene, state.preview_shown_line,
                state.preview_shown_line != SIZE_MAX, state.stage_background);
        } else {
            start_stage_fade(state, state.stage_scene, state.stage_line,
                             state.stage_line != SIZE_MAX,
                             state.stage_background);
        }
    }

    const bool was_fading_in = state.stage_fade.phase == stage_fade_phase::In;

    if (state.stage_fade.phase == stage_fade_phase::In) {
        if (state.export_mode) {
            ++state.stage_fade.frames;

            state.stage_fade.alpha = std::min(
                1.0f, static_cast<float>(state.stage_fade.frames) /
                          static_cast<float>(pacing_frames(
                              stage_fade_in_seconds, state.export_frame_rate)));

            if (state.stage_fade.frames >=
                pacing_frames(stage_fade_in_seconds, state.export_frame_rate)) {
                state.stage_fade.alpha = 1.0f;
                state.stage_fade.phase = stage_fade_phase::Out;
                state.stage_fade.frames = 0;
            }
        } else {
            state.stage_fade.alpha += frame.dt / stage_fade_in_seconds;

            if (state.stage_fade.alpha >= 1.0f) {
                state.stage_fade.alpha = 1.0f;
                state.stage_fade.phase = stage_fade_phase::Out;
            }
        }
    } else if (state.stage_fade.phase == stage_fade_phase::Out) {
        if (state.export_mode) {
            ++state.stage_fade.frames;

            state.stage_fade.alpha = std::max(
                0.0f, 1.0f - static_cast<float>(state.stage_fade.frames) /
                                 static_cast<float>(
                                     pacing_frames(stage_fade_out_seconds,
                                                   state.export_frame_rate)));

            if (state.stage_fade.frames >=
                pacing_frames(stage_fade_out_seconds,
                              state.export_frame_rate)) {
                state.stage_fade.alpha = 0.0f;
                state.stage_fade.phase = stage_fade_phase::None;
                state.stage_fade.frames = 0;
            }
        } else {
            state.stage_fade.alpha -= frame.dt / stage_fade_out_seconds;

            if (state.stage_fade.alpha <= 0.0f) {
                state.stage_fade.alpha = 0.0f;
                state.stage_fade.phase = stage_fade_phase::None;
            }
        }
    }

    const bool committed =
        was_fading_in && state.stage_fade.phase == stage_fade_phase::Out;

    if (committed) {
        if (preview) {
            state.preview_shown_scene = target_scene;
            state.preview_shown_line = target_line_index;
            state.preview_shown_valid = true;
        } else {
            state.stage_scene = target_scene;
            state.stage_line = target_line_index;
        }

        state.stage_background = target_background;
        state.stage_initialized = true;
    }

    const bool fade_active = state.stage_fade.phase != stage_fade_phase::None;
    const bool draw_old = state.stage_fade.phase == stage_fade_phase::In;

    std::size_t draw_scene = target_scene;
    std::size_t draw_line_index = target_line_index;
    const data::script_line *draw_line = target_line;
    const std::string *draw_image = target_image;

    if (draw_old) {
        draw_scene = state.stage_fade.scene;
        draw_line_index = state.stage_fade.line;

        if (draw_scene != SIZE_MAX && draw_line_index != SIZE_MAX) {
            draw_line = line_at(*script, draw_scene, draw_line_index);
        } else {
            draw_line = nullptr;
        }

        draw_image = &state.stage_fade.background;
    }

    draw_background(game, frame, state, draw_image);

    {
        const float sprite_opacity =
            state.stage_fade.phase == stage_fade_phase::None
                ? 1.0f
                : 1.0f - state.stage_fade.alpha;

        draw_sprites(game, frame, state, draw_line, sprite_opacity);
    }

    if (fade_active && state.stage_fade.alpha > 0.0f) {
        const engine::ui::rect screen{0.0f, 0.0f,
                                      static_cast<float>(frame.dp_width),
                                      static_cast<float>(frame.dp_height)};

        frame.draw->fill(
            screen,
            engine::ui::color{
                0, 0, 0,
                static_cast<std::uint8_t>(
                    std::clamp(state.stage_fade.alpha, 0.0f, 1.0f) * 255.0f)});
    }

    if (!fade_active) {
        if (state.dialogue_scroll_scene != target_scene ||
            state.dialogue_scroll_line != target_line_index) {
            state.dialogue_scroll_scene = target_scene;
            state.dialogue_scroll_line = target_line_index;

            engine::ui::widget_state &scroll =
                frame.state(engine::ui::widget_key("script-dialogue-scroll"));

            scroll.scroll = 0.0f;
            scroll.scroll_shown = 0.0f;
        }

        draw_script_dialogue(game, frame, preview ? target_line : draw_line,
                             preview ? &state.preview_typer : nullptr);
    }

    if (preview) {
        if (!fade_active) {
            state.preview_shown_scene = target_scene;
            state.preview_shown_line = target_line_index;
            state.preview_shown_valid = true;
            state.stage_background = target_background;
            state.stage_initialized = true;
        }
    } else if (!fade_active) {
        state.stage_scene = target_scene;
        state.stage_line = target_line_index;
        state.stage_background = target_background;
        state.stage_initialized = true;
    }

    if (!preview || fade_active || state.black.blocking()) {
        return;
    }

    if (state.preview_line < state.preview_end &&
        state.played_token != state.preview_line) {
        state.played_token = state.preview_line;
        start_preview_line(game, state, map, target_scene, target_line);
    }

    state.preview_typer.advance(frame.dt);

    if (state.export_mode) {
        ++state.preview_typer_frames;

        const int characters = target_line != nullptr
                                   ? static_cast<int>(engine::core::utf8_count(
                                         target_line->text.c_str()))
                                   : 0;

        const int typing_frames = std::max(
            1, static_cast<int>(std::ceil(static_cast<double>(characters) *
                                          state.export_frame_rate /
                                          video::export_typing_speed)));

        if (state.preview_typer_frames >= typing_frames) {
            state.preview_typer.finish();
        }
    }

    if (state.voice_mode == voice_preview_mode::Line) {
        if (state.voice_pending || !state.voice_finished ||
            !state.preview_typer.complete()) {
            return;
        }

        advance_script_preview(game);

        return;
    }

    if (!state.preview_typer.complete()) {
        state.preview_timer = 0.0f;

        return;
    }

    if (state.export_mode) {
        ++state.preview_delay_frames;

        if (state.preview_delay_frames >=
            pacing_frames(preview_auto_delay, state.export_frame_rate)) {
            advance_script_preview(game);
        }

        return;
    }

    state.preview_timer += frame.dt;

    if (state.preview_timer >= preview_auto_delay) {
        advance_script_preview(game);
    }
}

} // namespace mano::game::ui::script_edit
