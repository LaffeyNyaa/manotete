#include "manotete/game/ui/character_edit_form.h"

#include <algorithm>
#include <cstddef>
#include <string>
#include <tuple>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/ui/character_edit_fields.h"
#include "manotete/game/ui/character_edit_layout.h"
#include "manotete/game/ui/editor_host.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/panel_block.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using detail::character_edit_fields;
using engine::ui::frame;
using engine::ui::rect;
} // namespace

void ui::editor_host::sync_character(character_state &view,
                                     const data::character &entry) const {
    core::game &game = owner();
    view.synced_character = game.character_editor().character_index;
    view.synced_id = entry.id;

    store_text(view.name, entry.name);

    const auto [red, green, blue] = entry.color;

    store_formatted(view.red, "{}", static_cast<unsigned>(red));

    store_formatted(view.green, "{}", static_cast<unsigned>(green));

    store_formatted(view.blue, "{}", static_cast<unsigned>(blue));

    view.gender_index = std::clamp(
        static_cast<int>(entry.gender), 0,
        static_cast<int>(character_edit_fields::gender_option_count()) - 1);

    view.tts_index =
        std::clamp(static_cast<int>(entry.speech_language), 0,
                   static_cast<int>(data::tts_language::Count) - 1);

    view.gender_open = false;
    view.tts_open = false;
    view.expressions = reorder_list_view{};
}

void ui::editor_host::draw_fields(frame &frame, character_state &view,
                                  data::character &entry, const rect &content,
                                  const edit_metrics &metrics,
                                  panel_block &panel) const {
    core::game &game = owner();
    const row_boxes name_row = split_row(content, metrics.name_top);
    const row_boxes color_row = split_row(content, metrics.color_top);
    const row_boxes gender_row = split_row(content, metrics.gender_top);
    const row_boxes tts_row = split_row(content, metrics.tts_top);

    character_edit_fields::draw_labels(frame, name_row, color_row, gender_row,
                                       tts_row);

    character_edit_fields::draw_name_and_color(game, frame, view, entry,
                                               name_row, color_row, metrics);

    character_edit_fields::draw_gender_dropdown(game, frame, view, entry,
                                                gender_row, panel);

    character_edit_fields::draw_tts_and_terms(game, frame, view, entry, tts_row,
                                              metrics, panel);
}
} // namespace manotete::game::ui
