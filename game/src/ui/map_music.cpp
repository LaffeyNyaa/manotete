#include <algorithm>
#include <cstddef>
#include <optional>
#include <string_view>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/media/audio.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/play/music_arbitrator.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/editor_host.h"
#include "manotete/game/ui/map_edit_actions.h"
#include "manotete/game/ui/map_music_internal_types.h"
#include "manotete/game/ui/map_music_modal.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using detail::map_music_modal;
using engine::ui::frame;
using engine::ui::rect;
using engine::ui::widget_key;
} // namespace

void ui::editor_host::stop_music_preview() const {
    core::game &game = owner();

    if (!game.map_editor().music_preview_index.has_value()) {
        return;
    }

    game.map_editor().music_preview_index = std::nullopt;

    if (game.audio() != nullptr) {
        game.music_arbitrator()->release_music(*game.audio(),
                                               &music_preview_owner);
    }
}

void ui::editor_host::draw_map_music_modal(frame &frame,
                                           map_state &view) const {
    core::game &game = owner();
    data::map *map_data = game.current_map();

    if (map_data == nullptr) {
        return;
    }

    map_music_modal::sync_preview(game);

    music_modal_layout layout =
        map_music_modal::measure_modal(map_data->musics.size());

    const float opacity = engine::ui::modal_alpha(view.music_modal.current);
    const bool ready = game.map_editor().music_modal_open && opacity >= 1.0F;

    const dialog_window shell(frame,
                              {
                                  .width = music_panel_width,
                                  .height = layout.shell_height,
                                  .margin = music_modal_margin,
                              },
                              engine::i18n::tr(engine::i18n::key::mapMusic),
                              view.music_modal.current, ready);

    const rect content = shell.content();
    layout.list_height = std::max(0.0F, content.h - layout.chrome);

    layout.list_box = {
        .x = content.x,
        .y = content.y + music_list_top,
        .w = content.w,
        .h = layout.list_height,
    };

    layout.rows_width = engine::ui::widget_detail::scroll_content_width(
        layout.list_box, layout.rows_height);

    const float add_width =
        button_width(frame, engine::i18n::tr(engine::i18n::key::musicAdd));

    layout.add_box = {
        .x = content.right() - add_width,
        .y = content.y + music_header_top,
        .w = add_width,
        .h = music_bar_header_height,
    };

    engine::ui::button_style add_style;
    add_style.alpha = opacity;

    if (frame.buttons().button(widget_key("music-add"), layout.add_box,
                               engine::i18n::tr(engine::i18n::key::musicAdd),
                               add_style)) {
        game.open_dialog(core::dialog_kind::MapMusic,
                         engine::i18n::key::filterMusic, "mp3;ogg");
    }

    map_music_modal::draw_header_and_rows(frame, game, *map_data, content,
                                          layout, opacity);

    const float close_width =
        button_width(frame, engine::i18n::tr(engine::i18n::key::musicClose));

    const rect close_box{
        .x = content.right() - close_width,
        .y = content.bottom() - engine::ui::theme::modal_footer_height,
        .w = close_width,
        .h = engine::ui::theme::modal_footer_height,
    };

    engine::ui::button_style close_style;
    close_style.alpha = opacity;

    if (frame.buttons().button(widget_key("music-close"), close_box,
                               engine::i18n::tr(engine::i18n::key::musicClose),
                               close_style)) {
        game.map_editor().music_modal_open = false;
        game.editors_ui().stop_music_preview();
    }
}
} // namespace manotete::game::ui
