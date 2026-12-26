#include <cstddef>
#include <optional>
#include <string_view>
#include <tuple>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/ui/character_edit_layout.h"
#include "manotete/game/ui/character_edit_terms_internal_types.h"
#include "manotete/game/ui/character_edit_terms_modal.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/editor_host.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screens.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using detail::character_edit_terms_modal;
using engine::ui::frame;
using engine::ui::rect;

constexpr float terms_panel_width = 640.0F;
} // namespace

void ui::editor_host::draw_terms_modal(frame &frame, float opacity,
                                       bool interactive) const {
    core::game &game = owner();
    data::character *entry = game.current_character();

    if (entry == nullptr) {
        return;
    }

    const terms_layout metrics =
        character_edit_terms_modal::measure(frame, entry->terms.size());

    const dialog_window shell(frame,
                              {
                                  .width = terms_panel_width,
                                  .height = metrics.list.height,
                                  .margin = page_padding_y,
                              },
                              engine::i18n::tr(engine::i18n::key::termsTitle),
                              opacity, interactive && opacity >= 1.0F);

    const float alpha = shell.alpha();
    const rect content = shell.content();

    const rect list_box{
        .x = content.x,
        .y = content.y + metrics.list.list_y,
        .w = content.w,
        .h = metrics.list.list_height,
    };

    character_edit_terms_modal::draw_header(
        frame, content, metrics, alpha,
        entry->terms.size() >= data::term_capacity, *entry);

    character_edit_terms_modal::draw_rows(frame, game, *entry, list_box,
                                          metrics, alpha);

    character_edit_terms_modal::draw_notice(frame, list_box, metrics, alpha);

    character_edit_terms_modal::draw_footer(frame, game, content, metrics.list,
                                            alpha, shell.ready());
}

void ui::editor_host::close_terms_modal() const {
    core::game &game = owner();
    core::character_editor_state &editor = game.character_editor();

    if (!editor.terms_modal_open) {
        return;
    }

    if (data::character *entry = game.current_character()) {
        entry->terms = editor.terms_snapshot;
        std::ignore = game.data()->character_save(*entry);
    }

    editor.terms_modal_open = false;
}

void ui::editor_host::confirm_terms_modal() const {
    core::game &game = owner();
    core::character_editor_state &editor = game.character_editor();

    if (!editor.terms_modal_open) {
        return;
    }

    if (data::character *entry = game.current_character()) {
        std::ignore = game.data()->character_save(*entry);
    }

    editor.terms_modal_open = false;
}
} // namespace manotete::game::ui
