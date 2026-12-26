#include "manotete/game/ui/character_edit_presets.h"

#include <algorithm>
#include <iterator>
#include <ranges>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/ui/character_edit_presets_commit.h"
#include "manotete/game/ui/character_edit_presets_modal_internal.h"
#include "manotete/game/ui/character_edit_presets_shared.h"
#include "manotete/game/ui/editor_host.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/state.h"
#include "manotete/game/ui/voice_preview.h"

namespace manotete::game::ui {
namespace {
using detail::character_edit_presets_commit;
using engine::ui::widget_key;
} // namespace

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
        character_edit_presets_commit::open_presets_modal(game, frame);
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
            character_edit_presets_commit::remove_voice_file(game, relative);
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

    if (!character_edit_presets_commit::presets_valid(game, *entry)) {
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

    character_edit_presets_commit::remove_unreferenced_voices(game, *entry,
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
