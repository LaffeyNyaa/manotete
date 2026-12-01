#include "script_edit_document.h"

#include <algorithm>
#include <string>

#include "mano/engine/i18n/locale.h"

#include "mano/game/core/state.h"
#include "mano/game/data/script.h"
#include "mano/game/ui/state.h"

namespace mano::game::ui::script_edit {

data::script_document *current_script(core::state &game) {
    const std::size_t index = game.script_editor.script_index;
    auto &scripts = game.data->scripts();

    return index < scripts.size() ? &scripts[index] : nullptr;
}

const data::map *bound_map(core::state &game) {
    data::script_document *script = current_script(game);

    if (script == nullptr) {
        return nullptr;
    }

    for (const data::map &entry : game.data->maps()) {
        if (entry.id == script->map_id) {
            return &entry;
        }
    }

    return nullptr;
}

data::script_scene_entry *selected_scene(core::state &game) {
    script_state *state = game.script_view.get();
    data::script_document *script = current_script(game);

    if (state == nullptr || script == nullptr ||
        state->scene_index >= script->scenes.size()) {
        return nullptr;
    }

    return &script->scenes[state->scene_index];
}

data::script_line *selected_line(core::state &game) {
    data::script_scene_entry *scene = selected_scene(game);

    if (scene == nullptr || game.script_view == nullptr ||
        game.script_view->line_index >= scene->lines.size()) {
        return nullptr;
    }

    return &scene->lines[game.script_view->line_index];
}

const data::character *character_by_id(core::state &game,
                                       const std::string &id) {
    for (const data::character &entry : game.data->characters()) {
        if (entry.id == id) {
            return &entry;
        }
    }

    return nullptr;
}

void save_script(core::state &game) {
    data::script_document *script = current_script(game);

    if (script == nullptr) {
        return;
    }

    game.data->script_save(*script);
    mark_script_saved(game);
}

void mark_script_saved(core::state &game) {
    if (game.script_view == nullptr) {
        return;
    }

    game.script_view->saved_hold = 1.2f;
}

void apply_actor_change(core::state &game, std::size_t row, std::size_t field,
                        int index) {
    data::script_line *line = selected_line(game);

    if (line == nullptr || row >= line->actors.size()) {
        return;
    }

    data::script_actor &actor = line->actors[row];

    if (field == 0) {
        const std::vector<data::character> &characters =
            game.data->characters();

        if (index <= 0 || static_cast<std::size_t>(index) > characters.size()) {
            actor.character_id.clear();
            actor.expression.clear();
        } else {
            const data::character &character =
                characters[static_cast<std::size_t>(index) - 1];

            actor.character_id = character.id;

            actor.expression = character.expressions.empty()
                                   ? std::string()
                                   : character.expressions.front().name;
        }
    } else if (field == 1) {
        const data::character *character = nullptr;

        for (const data::character &entry : game.data->characters()) {
            if (entry.id == actor.character_id) {
                character = &entry;
                break;
            }
        }

        if (character != nullptr && index >= 0 &&
            static_cast<std::size_t>(index) < character->expressions.size()) {
            actor.expression =
                character->expressions[static_cast<std::size_t>(index)].name;
        } else {
            actor.expression.clear();
        }
    } else {
        if (line->actors.size() == 2) {
            actor.position = index == 0 ? 1 : 2;
        } else {
            actor.position = std::clamp(index, 0, 2);
        }
    }

    save_script(game);
}

void run_scene_op(core::state &game, edit_op op) {
    data::script_document *script = current_script(game);

    if (script == nullptr || game.script_view == nullptr) {
        return;
    }

    script_state &state = *game.script_view;
    const std::size_t count = script->scenes.size();
    const std::size_t at = std::min(state.scene_index, count);

    if (op == edit_op::Delete) {
        if (at >= count) {
            return;
        }

        open_script_delete(game, 0);
        state.delete_modal.target = 1.0f;
        return;
    }

    std::size_t result = at;

    if (op == edit_op::Add || op == edit_op::Insert ||
        op == edit_op::Duplicate) {
        std::string name = data::script_scene_name(*script);
        int map_scene = -1;

        if (op == edit_op::Duplicate && at < count) {
            const data::script_scene_entry &source = script->scenes[at];

            name = source.name + " " +
                   std::string(engine::i18n::tr(
                       engine::i18n::key::scriptActionDuplicate));

            map_scene = source.map_scene;
        }

        const int added = script->scene_add(name, map_scene);

        if (added < 0) {
            return;
        }

        const std::size_t from = static_cast<std::size_t>(added);

        if (op == edit_op::Duplicate && at < count) {
            script->scenes[from] = script->scenes[at];
        }

        if (op == edit_op::Add) {
            result = from;
        } else {
            const std::size_t to = std::min(at + 1, script->scenes.size() - 1);
            script->scene_move(from, to);
            result = to;
        }
    } else if (op == edit_op::Up && at > 0) {
        script->scene_move(at, at - 1);
        result = at - 1;
    } else if (op == edit_op::Down && at + 1 < count) {
        script->scene_move(at, at + 1);
        result = at + 1;
    }

    state.scene_index = result;
    state.line_index = 0;
    state.text_scene = SIZE_MAX;
    state.text_line = SIZE_MAX;
    save_script(game);
}

void run_line_op(core::state &game, edit_op op) {
    data::script_document *script = current_script(game);
    data::script_scene_entry *scene = selected_scene(game);

    if (script == nullptr || scene == nullptr || game.script_view == nullptr) {
        return;
    }

    script_state &state = *game.script_view;
    const std::size_t count = scene->lines.size();
    const std::size_t at = std::min(state.line_index, count);

    if (op == edit_op::Delete) {
        if (at >= count) {
            return;
        }

        open_script_delete(game, 1);
        state.delete_modal.target = 1.0f;
        return;
    }

    std::size_t result = at;

    if (op == edit_op::Add || op == edit_op::Insert ||
        op == edit_op::Duplicate) {
        std::string text;

        if (op == edit_op::Duplicate && at < count) {
            text = scene->lines[at].text;
        }

        const int added = script->line_add(state.scene_index, text);

        if (added < 0) {
            return;
        }

        const std::size_t from = static_cast<std::size_t>(added);

        if (op == edit_op::Duplicate && at < count) {
            scene->lines[from] = scene->lines[at];
        }

        if (op == edit_op::Add) {
            result = from;
        } else {
            const std::size_t to = std::min(at + 1, scene->lines.size() - 1);
            script->line_move(state.scene_index, from, to);
            result = to;
        }
    } else if (op == edit_op::Up && at > 0) {
        script->line_move(state.scene_index, at, at - 1);
        result = at - 1;
    } else if (op == edit_op::Down && at + 1 < count) {
        script->line_move(state.scene_index, at, at + 1);
        result = at + 1;
    }

    state.line_index = result;
    state.text_scene = SIZE_MAX;
    state.text_line = SIZE_MAX;
    save_script(game);
}

void open_script_delete(core::state &game, int target) {
    if (game.script_view == nullptr) {
        return;
    }

    game.script_view->delete_target = target;
}

} // namespace mano::game::ui::script_edit
