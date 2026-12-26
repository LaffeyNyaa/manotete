#include <algorithm>
#include <optional>
#include <string_view>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/ui/character_edit_presets.h"
#include "manotete/game/ui/character_edit_presets_modal_internal_types.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/editor_host.h"
#include "manotete/game/ui/presets_modal_page.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/state.h"
#include "manotete/game/ui/voice_preview.h"

namespace manotete::game::ui {
namespace {
using detail::presets_modal_page;
using engine::ui::frame;
using engine::ui::rect;
} // namespace

void ui::editor_host::draw_presets_modal(frame &frame, float opacity,
                                         bool interactive) const {
    core::game &game = owner();
    core::character_editor_state &editor = game.character_editor();
    data::character *entry = game.current_character();
    voice_preview *preview = game.preset_voice_preview();

    if (preview != nullptr) {
        preview->update(frame.metrics().dt());

        if (preview->failed()) {
            game.editors_ui().set_presets_message(
                engine::i18n::key::errVoiceUnreadable);
        }
    }

    if (entry == nullptr || game.character_view() == nullptr) {
        if (preview != nullptr) {
            preview->stop();
        }

        return;
    }

    character_state &view = *game.character_view();
    const float alpha = engine::ui::modal_alpha(opacity);

    presets_modal_page::clamp_preset_index(*entry, view);

    const presets_modal_metrics metrics = presets_modal_page::measure_modal(
        frame, static_cast<float>(frame.metrics().dp_height()) -
                   (page_padding_y * 2.0F));

    const dialog_window shell(frame,
                              {
                                  .width = presets_panel_width,
                                  .height = metrics.height,
                                  .margin = page_padding_y,
                              },
                              engine::i18n::tr(engine::i18n::key::presetsTitle),
                              opacity, interactive && alpha >= 1.0F);

    const rect content = shell.content();
    const bool ready = shell.ready();

    const float footer_top =
        content.y + content.h - engine::ui::theme::modal_footer_height;

    const float message_top =
        std::max(content.y, footer_top - message_gap - metrics.line);

    const float body_bottom = message_top - message_gap;

    const float body_top = content.y + presets_body_gap;

    presets_modal_page::draw_body(game, frame, *entry, view, content, body_top,
                                  body_bottom, alpha, ready,
                                  body_bottom - body_top >= metrics.detail_min);

    const std::string_view message{editor.presets_message.data()};

    presets_modal_page::draw_footer(
        game, frame, message, content,
        {.top = footer_top, .message_top = message_top, .line = metrics.line},
        alpha, ready);
}
} // namespace manotete::game::ui
