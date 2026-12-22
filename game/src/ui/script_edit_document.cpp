#include "manotete/game/ui/script_edit_document.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/game/core/state.h"
#include "manotete/game/data/script.h"
#include "manotete/game/ui/error_report.h"
#include "manotete/game/ui/script_cast.h"
#include "manotete/game/ui/script_edit_panels.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui::script_edit {
data::script_document *current_script(core::state &game) {
    const std::size_t index = game.script_editor.script_index;
    auto &scripts = game.data->scripts();
    return index < scripts.size() ? &scripts.at(index) : nullptr;
}

const data::map *bound_map(core::state &game) {
    data::script_document *script = current_script(game);

    if (script == nullptr) {
        return nullptr;
    }

    // The captured map leads while it still names the binding, so a device
    // without the map draws the script from the snapshot; a freshly rebound
    // script reads the new library map until its next save recaptures.
    if (script->snapshot.bound_map.has_value()) {
        const data::map &captured = *script->snapshot.bound_map;

        if (captured.id == script->map_id) {
            return &captured;
        }

        const auto found = std::ranges::find_if(
            game.data->maps(), [script](const data::map &entry) {
                return entry.id == script->map_id;
            });

        if (found != std::ranges::end(game.data->maps())) {
            return &*found;
        }

        return &captured;
    }

    const auto found = std::ranges::find_if(
        game.data->maps(), [script](const data::map &entry) {
            return entry.id == script->map_id;
        });

    return found != std::ranges::end(game.data->maps()) ? &*found : nullptr;
}

data::script_scene_entry *selected_scene(core::state &game) {
    script_state *state = game.script_view.get();
    data::script_document *script = current_script(game);

    if (state == nullptr || script == nullptr ||
        state->scene_index >= script->scenes.size()) {
        return nullptr;
    }

    return &script->scenes.at(state->scene_index);
}

data::script_line *selected_line(core::state &game) {
    data::script_scene_entry *scene = selected_scene(game);

    if (scene == nullptr || game.script_view == nullptr ||
        game.script_view->line_index >= scene->lines.size()) {
        return nullptr;
    }

    return &scene->lines.at(game.script_view->line_index);
}

/// The pointer may reach into the current script's snapshot, which stays put
/// while its document does; callers read it within one frame, never across a
/// scripts-vector edit.
const data::character *character_by_id(core::state &game, std::string_view id) {
    // The snapshot entry wins: a device without the character still speaks
    // with the captured name, colour and sprites, and a library edit does not
    // rewrite what the script saved.
    if (const data::script_document *script = current_script(game);
        script != nullptr) {
        const auto captured = std::ranges::find_if(
            script->snapshot.characters,
            [&id](const data::character &entry) { return entry.id == id; });

        if (captured != std::ranges::end(script->snapshot.characters)) {
            return &*captured;
        }
    }

    const auto found = std::ranges::find_if(
        game.data->characters(),
        [&id](const data::character &entry) { return entry.id == id; });

    return found != std::ranges::end(game.data->characters()) ? &*found
                                                              : nullptr;
}

void save_script(core::state &game) {
    data::script_document *script = current_script(game);

    if (script == nullptr) {
        return;
    }

    if (!game.data->script_save(*script)) {
        if (game.script_view != nullptr) {
            game.script_view->saved_hold = 0.0F;
        }

        const std::string title(
            engine::i18n::tr(engine::i18n::key::scriptEditorTitle));

        const std::string message(
            engine::i18n::tr(engine::i18n::key::errSaveFailed));

        show_error(game, title, message);

        return;
    }

    mark_script_saved(game);
}

void mark_script_saved(core::state &game) {
    if (game.script_view == nullptr) {
        return;
    }

    game.script_view->saved_hold = 1.2F;
}

void apply_actor_change(core::state &game, const speaker_field &target,
                        int index) {
    const std::size_t row = target.row;
    const std::size_t field = target.field;

    data::script_line *line = selected_line(game);

    if (line == nullptr || row >= line->actors.size()) {
        return;
    }

    data::script_actor &actor = line->actors.at(row);

    if (field == 0) {
        const std::vector<script_cast::character_choice> choices =
            script_cast::character_choices(game);

        if (index <= 0 || static_cast<std::size_t>(index) > choices.size()) {
            actor.character_id.clear();
            actor.expression.clear();
        } else {
            const script_cast::character_choice &choice =
                choices.at(static_cast<std::size_t>(index) - 1);

            actor.character_id = choice.id;

            const std::vector<std::string> expressions =
                script_cast::expression_choices(game, choice.id);

            actor.expression =
                expressions.empty() ? std::string() : expressions.front();
        }
    } else if (field == 1) {
        const std::vector<std::string> expressions =
            script_cast::expression_choices(game, actor.character_id);

        if (index >= 0 &&
            static_cast<std::size_t>(index) < expressions.size()) {
            actor.expression = expressions.at(static_cast<std::size_t>(index));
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
        return;
    }

    std::size_t result = at;

    if (op == edit_op::Add || op == edit_op::Insert ||
        op == edit_op::Duplicate) {
        const bool copying = op == edit_op::Duplicate && at < count;

        const std::string name = copying ? script->scenes.at(at).name
                                         : data::script_scene_name(*script);

        const std::optional<int> map_scene =
            copying ? script->scenes.at(at).map_scene : std::nullopt;

        const int added = script->scene_add(name, map_scene);

        if (added < 0) {
            return;
        }

        const auto from = static_cast<std::size_t>(added);

        if (copying) {
            script->scenes.at(from) = script->scenes.at(at);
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
    state.text_scene = std::nullopt;
    state.text_line = std::nullopt;
    reset_column_scroll(game);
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
        return;
    }

    std::size_t result = at;

    if (op == edit_op::Add || op == edit_op::Insert ||
        op == edit_op::Duplicate) {
        std::string text;

        if (op == edit_op::Duplicate && at < count) {
            text = scene->lines.at(at).text;
        }

        const std::optional<int> added =
            script->line_add(state.scene_index, text);

        if (!added.has_value()) {
            return;
        }

        const auto from = static_cast<std::size_t>(*added);

        if (op == edit_op::Duplicate && at < count) {
            scene->lines.at(from) = scene->lines.at(at);
        }

        if (op == edit_op::Add) {
            result = from;
        } else {
            const std::size_t to = std::min(at + 1, scene->lines.size() - 1);
            script->line_move({.scene = state.scene_index, .line = from}, to);
            result = to;
        }
    } else if (op == edit_op::Up && at > 0) {
        script->line_move({.scene = state.scene_index, .line = at}, at - 1);
        result = at - 1;
    } else if (op == edit_op::Down && at + 1 < count) {
        script->line_move({.scene = state.scene_index, .line = at}, at + 1);
        result = at + 1;
    }

    state.line_index = result;
    state.text_scene = std::nullopt;
    state.text_line = std::nullopt;

    if (op == edit_op::Add || op == edit_op::Insert ||
        op == edit_op::Duplicate) {
        reset_column_scroll(game);
    }

    save_script(game);
}

void open_script_delete(core::state &game, int target) {
    if (game.script_view == nullptr) {
        return;
    }

    game.script_view->delete_target = target;
    game.script_view->delete_modal.sync(true);
}
} // namespace manotete::game::ui::script_edit
