#include "manotete/game/ui/character_edit_presets.h"

#include <algorithm>
#include <iterator>
#include <ranges>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/ui/character_edit_presets_modal_internal.h"
#include "manotete/game/ui/character_edit_presets_shared.h"
#include "manotete/game/ui/editor_host.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/state.h"
#include "manotete/game/ui/voice_preview.h"

namespace manotete::game::ui {
namespace {
struct character_edit_presets_local {
    static bool presets_valid(core::game &game, const data::character &entry);
    static void remove_voice_file(core::game &game, std::string_view relative);

    static void

    remove_unreferenced_voices(core::game &game, const data::character &entry,
                               const std::vector<std::string> &candidates);

    static void open_presets_modal(core::game &game, frame &frame);
};
} // namespace
} // namespace manotete::game::ui

namespace manotete::game::ui {
void ui::editor_host::set_presets_message(std::string_view key) const {
    core::game &game = owner();
    const std::string_view message = engine::i18n::tr(key);

    editor::set_message(game.character_editor().presets_message.data(),
                        message);
}

void character_edit_presets_modal_internal_helpers::reset_preset_editors(
    frame &frame) {
    frame.scrolling().text_reset(engine::ui::widget_key("preset-name"));
    frame.scrolling().text_reset(engine::ui::widget_key("preset-speech"));
}

namespace {
/// Whether every preset can be committed: at most `max_presets` entries, each
/// with a unique trimmed name and a non-empty speech text, all within their
/// byte capacities. Reports the first problem in the modal's message line.
/// @param game Game services supplying state, settings and engine handles.
/// @param entry Single element of the caller's collection, read only.
/// @return True when the operation succeeded; false on refusal or failure.
/// @throws std::bad_alloc when allocating state or buffers.
bool character_edit_presets_local::presets_valid(core::game &game,
                                                 const data::character &entry) {
    if (entry.presets.size() > data::max_presets) {
        game.editors_ui().set_presets_message(
            engine::i18n::key::presetsErrorLimit);

        return false;
    }

    std::vector<std::string> names;
    names.reserve(entry.presets.size());

    for (const data::preset &item : entry.presets) {
        const std::string trimmed_name = data::name_trim(item.name);

        if (trimmed_name.empty()) {
            game.editors_ui().set_presets_message(
                engine::i18n::key::presetsErrorNameEmpty);

            return false;
        }

        if (trimmed_name.size() > data::preset_name_capacity) {
            game.editors_ui().set_presets_message(
                engine::i18n::key::presetsErrorNameLong);

            return false;
        }

        const std::string folded = data::name_folded(trimmed_name);

        if (std::ranges::find(names, folded) != names.end()) {
            game.editors_ui().set_presets_message(
                engine::i18n::key::presetsErrorNameTaken);

            return false;
        }

        names.push_back(folded);

        if (data::name_trim(item.text).empty()) {
            game.editors_ui().set_presets_message(
                engine::i18n::key::presetsErrorSpeechEmpty);

            return false;
        }

        if (item.text.size() > data::preset_text_capacity) {
            game.editors_ui().set_presets_message(
                engine::i18n::key::presetsErrorSpeechLong);

            return false;
        }
    }

    return true;
}

void character_edit_presets_local::remove_voice_file(
    core::game &game, std::string_view relative) {
    if (relative.empty()) {
        return;
    }

    engine::platform::file::file_io::remove_quiet(
        game.data()->path(std::string(relative)));
}

/// Deletes the given stored voice paths that no preset references any more, so
/// a replaced or removed voice never leaves its file behind.
/// @param game Game services supplying state, settings and engine handles.
/// @param entry Single element of the caller's collection, read only.
/// @param candidates Read-only std::vector<std::string> borrowed for the call.
/// @throws std::bad_alloc when allocating state or buffers.
void character_edit_presets_local::remove_unreferenced_voices(
    core::game &game, const data::character &entry,
    const std::vector<std::string> &candidates) {
    for (const std::string &relative : candidates) {
        if (relative.empty() || relative == entry.voice) {
            continue;
        }

        const bool referenced = std::ranges::any_of(
            entry.presets, [&relative](const data::preset &item) {
                return item.voice == relative;
            });

        if (!referenced) {
            character_edit_presets_local::remove_voice_file(game, relative);
        }
    }
}

void character_edit_presets_local::open_presets_modal(core::game &game,
                                                      frame &frame) {
    core::character_editor_state &editor = game.character_editor();
    data::character *entry = game.current_character();

    if (entry == nullptr || editor.presets_modal_open) {
        return;
    }

    if (game.preset_voice_preview() != nullptr) {
        game.preset_voice_preview()->stop();
    }

    editor.presets_snapshot = entry->presets;
    editor.presets_created_voices.clear();
    editor.presets_message.at(0) = '\0';
    editor.presets_modal_open = true;

    if (game.character_view() != nullptr) {
        game.character_view()->preset_index = 0;
    }

    frame.scrolling().scroll_reset(widget_key("presets-scroll"));
    character_edit_presets_modal_internal_helpers::reset_preset_editors(frame);
}
} // namespace

void ui::editor_host::draw_presets_field(frame &frame, const rect &content,
                                         const edit_metrics &metrics) const {
    core::game &game = owner();
    const row_boxes row = split_row(content, metrics.presets_top);

    screen_helpers::field_label(
        frame, row.label, engine::i18n::tr(engine::i18n::key::presetsField));

    const float width =
        button_width(frame, engine::i18n::tr(engine::i18n::key::presetsTitle)) +
        presets_side_button_extra;

    if (frame.buttons().button(
            widget_key("char-presets"),
            {
                .x = row.control.x,
                .y = metrics.presets_top,
                .w = width,
                .h = engine::ui::row_height,
            },
            engine::i18n::tr(engine::i18n::key::presetsTitle))) {
        character_edit_presets_local::open_presets_modal(game, frame);
    }
}

void ui::editor_host::close_presets_modal() const {
    core::game &game = owner();
    core::character_editor_state &editor = game.character_editor();

    if (!editor.presets_modal_open) {
        return;
    }

    if (game.preset_voice_preview() != nullptr) {
        game.preset_voice_preview()->stop();
    }

    if (data::character *entry = game.current_character()) {
        entry->presets = editor.presets_snapshot;
        std::ignore = game.data()->character_save(*entry);
    }

    std::ranges::for_each(
        editor.presets_created_voices, [&game](const std::string &relative) {
            character_edit_presets_local::remove_voice_file(game, relative);
        });

    editor.presets_created_voices.clear();
    editor.presets_modal_open = false;
}

void ui::editor_host::confirm_presets_modal() const {
    core::game &game = owner();
    core::character_editor_state &editor = game.character_editor();
    data::character *entry = game.current_character();

    if (!editor.presets_modal_open || entry == nullptr) {
        return;
    }

    if (!character_edit_presets_local::presets_valid(game, *entry)) {
        return;
    }

    std::ranges::for_each(entry->presets, [](data::preset &item) {
        item.name = data::name_trim(item.name);
    });

    std::vector<std::string> stale;

    stale.reserve(editor.presets_snapshot.size() +
                  editor.presets_created_voices.size());

    std::ranges::transform(editor.presets_snapshot, std::back_inserter(stale),
                           [](const data::preset &item) { return item.voice; });

    stale.insert(stale.end(), editor.presets_created_voices.begin(),
                 editor.presets_created_voices.end());

    character_edit_presets_local::remove_unreferenced_voices(game, *entry,
                                                             stale);

    if (!game.data()->character_save(*entry)) {
        game.editors_ui().set_presets_message(engine::i18n::key::errSaveFailed);
        return;
    }

    if (game.preset_voice_preview() != nullptr) {
        game.preset_voice_preview()->stop();
    }

    editor.presets_created_voices.clear();
    editor.presets_modal_open = false;
}
} // namespace manotete::game::ui
