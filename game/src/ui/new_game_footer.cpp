#include "manotete/game/ui/new_game_footer.h"

#include <algorithm>
#include <memory>
#include <string_view>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/new_game_metrics.h"
#include "manotete/game/ui/new_game_online.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using engine::ui::button_style;
using engine::ui::frame;
using engine::ui::rect;
namespace i18n = engine::i18n;
namespace theme = engine::ui::theme;
} // namespace

struct new_game_footer::impl {};

new_game_footer::new_game_footer() : impl_(std::make_unique<impl>()) {}

new_game_footer::~new_game_footer() = default;

void new_game_footer::draw_start_hint(frame &frame,
                                      const core::lobby_state &lobby,
                                      bool map_selected, bool map_has_scenes,
                                      const rect &message_box) {
    std::string_view hint;

    if (lobby.message.at(0) == '\0') {
        if (!map_selected) {
            hint = i18n::tr(i18n::key::hintSelectMap);
        } else if (!map_has_scenes) {
            hint = i18n::tr(i18n::key::hintMapNoScenes);
        }
    }

    if (!hint.empty()) {
        screen_helpers::label_elided(frame, message_box, hint, theme::body_size,
                                     theme::secondary);
    }
}

void new_game_footer::drop_role_modals(core::game &game,
                                       new_game_state &state) {
    state.role_add_open = false;
    state.role_add_index = 0;
    state.role_add_dropdown_open = false;
    state.role_add_modal.reset();
    state.role_list_modal.reset();
    state.role_list_cancelled = false;
    game.lobby().state().role_list_open = false;
}

void new_game_footer::draw(frame &frame, core::game &game, const rect &footer,
                           bool map_selected, bool map_has_scenes, bool ready) {
    std::string_view message;

    if (game.lobby().state().message.at(0) != '\0') {
        message = game.lobby().state().message.data();
    }

    const rect hint_box{
        .x = footer.x,
        .y = footer.y,
        .w = std::max(1.0F, footer.w - start_width - content_gap),
        .h = footer.h,
    };

    if (!message.empty()) {
        screen_helpers::label_elided(frame, hint_box, message, theme::body_size,
                                     theme::error);
    } else {
        draw_start_hint(frame, game.lobby().state(), map_selected,
                        map_has_scenes, hint_box);
    }

    button_style style;
    style.primary = true;
    style.disabled = !ready;
    style.font_size = theme::body_size;

    const rect start{
        .x = footer.right() - start_width,
        .y = footer.y,
        .w = start_width,
        .h = theme::modal_footer_height,
    };

    if (frame.buttons().button(widget_key("new-start"), start,
                               i18n::tr(i18n::key::commonStart), style)) {
        new_game_state &state = *game.new_view();

        drop_role_modals(game, state);
        new_game_online_helpers::close_online_voices(state);
        game.start_host();
    }
}
} // namespace manotete::game::ui
