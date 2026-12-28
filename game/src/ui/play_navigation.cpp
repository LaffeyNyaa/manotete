#include "manotete/game/ui/play_navigation.h"

#include <algorithm>
#include <string_view>

#include <SDL3/SDL.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/game/core/game.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/play/room.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/play_view.h"
#include "manotete/game/ui/screens.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
constexpr float return_confirmation_speed = 5.0F;
} // namespace

bool play_navigation::consume_enter(frame &frame) {
    const bool enter = frame.consume_key(SDLK_RETURN);
    const bool keypad_enter = frame.consume_key(SDLK_KP_ENTER);
    return enter || keypad_enter;
}

void play_navigation::leave_play(core::game &game) {
    if (game.active_play_driver() != nullptr) {
        game.active_play_driver()->stop_history_voice();
    }

    if (game.recordings().playback() != nullptr) {
        game.stop_recording_playback();
        game.screens().set_screen(core::screen::RecordingManager);
        return;
    }

    game.screens().set_screen(core::screen::Menu);
}

void play_navigation::clear_text_focus(frame &frame) {
    frame.focus().set_focus_id(0);
    frame.focus().clear_text_focus();
}

bool play_navigation::overlay_visible(const core::game &game) {
    if (overlay_blocking(game) ||
        game.packages().active_modal() != core::package_modal::None) {
        return true;
    }

    return game.overlays() != nullptr && (game.overlays()->busy.visible() ||
                                          game.overlays()->error.visible());
}

void play_navigation::open_return_confirmation(core::game &game, frame &frame) {
    if (game.active_play_room() == nullptr) {
        return;
    }

    game.close_play_layers();
    game.return_menu_confirm_open() = true;
    clear_text_focus(frame);
}

void play_navigation::draw_return_confirmation(core::game &game, frame &frame,
                                               bool interactive) {
    const float target = game.return_menu_confirm_open() ? 1.0F : 0.0F;
    const float step = frame.metrics().dt() * return_confirmation_speed;

    if (game.return_menu_confirm_alpha() < target) {
        game.return_menu_confirm_alpha() =
            std::min(target, game.return_menu_confirm_alpha() + step);
    } else if (game.return_menu_confirm_alpha() > target) {
        game.return_menu_confirm_alpha() =
            std::max(target, game.return_menu_confirm_alpha() - step);
    }

    if (game.return_menu_confirm_alpha() <= 0.0F || overlay_visible(game)) {
        return;
    }

    const bool replay = game.recordings().playback() != nullptr;

    const std::string_view title =
        engine::i18n::tr(replay ? engine::i18n::key::playReplayReturnTitle
                                : engine::i18n::key::playReturnMenuTitle);

    const std::string_view text =
        engine::i18n::tr(replay ? engine::i18n::key::playReplayReturnConfirm
                                : engine::i18n::key::playReturnMenuConfirm);

    const std::string_view confirm =
        engine::i18n::tr(replay ? engine::i18n::key::commonConfirm
                                : engine::i18n::key::commonBackToMenu);

    const card_dialog_action action = cards_helpers::draw_package_modal(
        frame, game.return_menu_confirm_alpha(),
        interactive && game.return_menu_confirm_open(), title, text, confirm,
        true);

    if (!interactive) {
        return;
    }

    if (action == card_dialog_action::Confirm) {
        play_view::close_return_menu_confirmation(game);
        clear_text_focus(frame);
        leave_play(game);
    } else if (action == card_dialog_action::Cancel) {
        game.return_menu_confirm_open() = false;
        clear_text_focus(frame);
    }
}

void play_navigation::handle_keys(core::game &game, frame &frame,
                                  bool blocked) {
    const bool confirmation_visible = game.return_menu_confirm_open() ||
                                      game.return_menu_confirm_alpha() > 0.0F;

    if (!blocked && game.return_menu_confirm_open()) {
        if (screen_helpers::consume_escape(frame)) {
            game.return_menu_confirm_open() = false;
            clear_text_focus(frame);
        }

        if (game.return_menu_confirm_open() && consume_enter(frame)) {
            play_view::close_return_menu_confirmation(game);
            clear_text_focus(frame);
            leave_play(game);
        }
    } else if (!blocked && !confirmation_visible &&
               screen_helpers::consume_escape(frame)) {
        if (frame.focus().text_focus_id() != 0 ||
            frame.focus().focus_id() == widget_key("play-chat")) {
            clear_text_focus(frame);
        } else if (!game.play_view()->on_action(game)) {
            open_return_confirmation(game, frame);
        }
    }
}
} // namespace manotete::game::ui
