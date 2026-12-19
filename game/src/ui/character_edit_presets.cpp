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
#include "manotete/game/core/state.h"
#include "manotete/game/data/model.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/ui/character_edit_presets_modal_internal.h"
#include "manotete/game/ui/character_edit_presets_shared.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/state.h"
#include "manotete/game/ui/voice_preview.h"

namespace manotete::game::ui {
void set_presets_message(core::state &game, std::string_view key) {
    const std::string_view message = engine::i18n::tr(key);
    editor::set_message(game.character_editor.presets_message.data(), message);
}

void reset_preset_editors(frame_state &frame) {
    engine::ui::text_reset(frame, engine::ui::widget_key("preset-name"));
    engine::ui::text_reset(frame, engine::ui::widget_key("preset-speech"));
}

namespace {
/// Whether every preset can be committed: at most `max_presets` entries, each
/// with a unique trimmed name and a non-empty speech text, all within their
/// byte capacities. Reports the first problem in the modal's message line.
bool presets_valid(core::state &game, const data::character &entry) {
    if (entry.presets.size() > data::max_presets) {
        set_presets_message(game, engine::i18n::key::presetsErrorLimit);
        return false;
    }

    std::vector<std::string> names;
    names.reserve(entry.presets.size());

    for (const data::preset &item : entry.presets) {
        const std::string trimmed_name = data::name_trim(item.name);

        if (trimmed_name.empty()) {
            set_presets_message(game, engine::i18n::key::presetsErrorNameEmpty);
            return false;
        }

        if (trimmed_name.size() > data::preset_name_capacity) {
            set_presets_message(game, engine::i18n::key::presetsErrorNameLong);
            return false;
        }

        const std::string folded = data::name_folded(trimmed_name);

        if (std::ranges::find(names, folded) != names.end()) {
            set_presets_message(game, engine::i18n::key::presetsErrorNameTaken);
            return false;
        }

        names.push_back(folded);

        if (data::name_trim(item.text).empty()) {
            set_presets_message(game,
                                engine::i18n::key::presetsErrorSpeechEmpty);

            return false;
        }

        if (item.text.size() > data::preset_text_capacity) {
            set_presets_message(game,
                                engine::i18n::key::presetsErrorSpeechLong);

            return false;
        }
    }

    return true;
}

void remove_voice_file(core::state &game, std::string_view relative) {
    if (relative.empty()) {
        return;
    }

    engine::platform::file::remove_quiet(
        game.data->path(std::string(relative)));
}

/// Deletes the given stored voice paths that no preset references any more, so
/// a replaced or removed voice never leaves its file behind.
void remove_unreferenced_voices(core::state &game, const data::character &entry,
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
            remove_voice_file(game, relative);
        }
    }
}

void open_presets_modal(core::state &game, frame_state &frame) {
    core::character_editor_state &editor = game.character_editor;
    data::character *entry = editor::current_character(game);

    if (entry == nullptr || editor.presets_modal_open) {
        return;
    }

    if (game.preset_voice_preview != nullptr) {
        game.preset_voice_preview->stop();
    }

    editor.presets_snapshot = entry->presets;
    editor.presets_created_voices.clear();
    editor.presets_message.at(0) = '\0';
    editor.presets_modal_open = true;

    if (game.character_view != nullptr) {
        game.character_view->preset_index = 0;
    }

    engine::ui::scroll_reset(frame, widget_key("presets-scroll"));
    reset_preset_editors(frame);
}
} // namespace

void draw_presets_field(core::state &game, frame_state &frame,
                        const rect &content, const edit_metrics &metrics) {
    const row_boxes row = split_row(content, metrics.presets_top);

    field_label(frame, row.label,
                engine::i18n::tr(engine::i18n::key::presetsField));

    const float width =
        button_width(frame, engine::i18n::tr(engine::i18n::key::presetsTitle)) +
        presets_side_button_extra;

    if (engine::ui::button(frame, widget_key("char-presets"),
                           {
                               .x = row.control.x,
                               .y = metrics.presets_top,
                               .w = width,
                               .h = engine::ui::row_height,
                           },
                           engine::i18n::tr(engine::i18n::key::presetsTitle))) {
        open_presets_modal(game, frame);
    }
}

void close_presets_modal(core::state &game) {
    core::character_editor_state &editor = game.character_editor;

    if (!editor.presets_modal_open) {
        return;
    }

    if (game.preset_voice_preview != nullptr) {
        game.preset_voice_preview->stop();
    }

    if (data::character *entry = editor::current_character(game)) {
        entry->presets = editor.presets_snapshot;
        std::ignore = game.data->character_save(*entry);
    }

    std::ranges::for_each(editor.presets_created_voices,
                          [&game](const std::string &relative) {
                              remove_voice_file(game, relative);
                          });

    editor.presets_created_voices.clear();
    editor.presets_modal_open = false;
}

void confirm_presets_modal(core::state &game) {
    core::character_editor_state &editor = game.character_editor;
    data::character *entry = editor::current_character(game);

    if (!editor.presets_modal_open || entry == nullptr) {
        return;
    }

    if (!presets_valid(game, *entry)) {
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

    remove_unreferenced_voices(game, *entry, stale);

    if (!game.data->character_save(*entry)) {
        set_presets_message(game, engine::i18n::key::errSaveFailed);
        return;
    }

    if (game.preset_voice_preview != nullptr) {
        game.preset_voice_preview->stop();
    }

    editor.presets_created_voices.clear();
    editor.presets_modal_open = false;
}
} // namespace manotete::game::ui
