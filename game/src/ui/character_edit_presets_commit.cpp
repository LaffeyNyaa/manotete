#include "manotete/game/ui/character_edit_presets_commit.h"

#include <algorithm>
#include <ranges>
#include <string>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/ui/character_edit_presets_modal_internal.h"
#include "manotete/game/ui/editor_host.h"
#include "manotete/game/ui/state.h"
#include "manotete/game/ui/voice_preview.h"

namespace manotete::game::ui::detail {
namespace {
using engine::ui::widget_key;
} // namespace

bool character_edit_presets_commit::presets_valid(
    core::game &game, const data::character &entry) {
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

void character_edit_presets_commit::remove_voice_file(
    core::game &game, std::string_view relative) {
    if (relative.empty()) {
        return;
    }

    engine::platform::file::file_io::remove_quiet(
        game.data()->path(std::string(relative)));
}

void character_edit_presets_commit::remove_unreferenced_voices(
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
            character_edit_presets_commit::remove_voice_file(game, relative);
        }
    }
}

void character_edit_presets_commit::open_presets_modal(core::game &game,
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
} // namespace manotete::game::ui::detail
