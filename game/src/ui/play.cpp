#include <algorithm>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include <SDL3/SDL.h>

#include "manotete/engine/core/utf8.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/game/core/game.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/play/room.h"
#include "manotete/game/play/room_driver.h"
#include "manotete/game/play/rules.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screens.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
struct play_local {
    static void open_return_menu_confirmation(core::game &game, frame &frame);

    static void leave_play(core::game &game);

    static void draw_return_menu_confirmation(core::game &game, frame &frame,
                                              bool interactive);

    static void handle_play_keys(core::game &game, frame &frame, bool blocked);
    static bool consume_enter(frame &frame);
    static void clear_text_focus(frame &frame);
};
} // namespace
} // namespace manotete::game::ui

namespace manotete::game::ui {
namespace {
constexpr float return_menu_confirm_speed = 5.0F;

bool play_local::consume_enter(frame &frame) {
    const bool enter = frame.consume_key(SDLK_RETURN);
    const bool keypad_enter = frame.consume_key(SDLK_KP_ENTER);
    return enter || keypad_enter;
}

bool overlay_layer_visible(const core::game &game) {
    if (overlay_blocking(game) ||
        game.packages().active_modal() != core::package_modal::None) {
        return true;
    }

    return game.overlays() != nullptr && (game.overlays()->busy.visible() ||
                                          game.overlays()->error.visible());
}

bool native_dialog_open(const core::game &game) {
    if (game.dialogs().mutex() == nullptr) {
        return false;
    }

    SDL_LockMutex(game.dialogs().mutex());
    const bool open = game.dialogs().active_kind() != core::dialog_kind::None;
    SDL_UnlockMutex(game.dialogs().mutex());

    return open;
}

bool navigation_blocked(const core::game &game, const frame &frame) {
    return frame.focus().blocked() || native_dialog_open(game) ||
           overlay_layer_visible(game);
}

void play_local::open_return_menu_confirmation(core::game &game, frame &frame) {
    if (game.active_play_room() == nullptr) {
        return;
    }

    game.close_play_layers();
    game.return_menu_confirm_open() = true;
    frame.focus().set_focus_id(0);
    frame.focus().clear_text_focus();
}

void play_local::clear_text_focus(frame &frame) {
    frame.focus().set_focus_id(0);
    frame.focus().clear_text_focus();
}

void play_local::leave_play(core::game &game) {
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

void play_local::draw_return_menu_confirmation(core::game &game, frame &frame,
                                               bool interactive) {
    const float target = game.return_menu_confirm_open() ? 1.0F : 0.0F;
    const float step = frame.metrics().dt() * return_menu_confirm_speed;

    if (game.return_menu_confirm_alpha() < target) {
        game.return_menu_confirm_alpha() =
            std::min(target, game.return_menu_confirm_alpha() + step);
    } else if (game.return_menu_confirm_alpha() > target) {
        game.return_menu_confirm_alpha() =
            std::max(target, game.return_menu_confirm_alpha() - step);
    }

    if (game.return_menu_confirm_alpha() <= 0.0F ||
        overlay_layer_visible(game)) {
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
        play_local::clear_text_focus(frame);
        play_local::leave_play(game);
    } else if (action == card_dialog_action::Cancel) {
        game.return_menu_confirm_open() = false;
        play_local::clear_text_focus(frame);
    }
}

/// Escape closes the confirmation, then focus, then layers; Enter inside the
/// confirmation leaves the game.
/// @param game Game services supplying state, settings and engine handles.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param blocked True to enable blocked; false to leave it off.
void play_local::handle_play_keys(core::game &game, frame &frame,
                                  bool blocked) {
    const bool confirmation_visible = game.return_menu_confirm_open() ||
                                      game.return_menu_confirm_alpha() > 0.0F;

    if (!blocked && game.return_menu_confirm_open()) {
        if (screen_helpers::consume_escape(frame)) {
            game.return_menu_confirm_open() = false;
            play_local::clear_text_focus(frame);
        }

        if (game.return_menu_confirm_open() &&
            play_local::consume_enter(frame)) {
            play_view::close_return_menu_confirmation(game);
            play_local::clear_text_focus(frame);
            play_local::leave_play(game);
        }
    } else if (!blocked && !confirmation_visible &&
               screen_helpers::consume_escape(frame)) {
        if (frame.focus().text_focus_id() != 0 ||
            frame.focus().focus_id() == widget_key("play-chat")) {
            play_local::clear_text_focus(frame);
        } else if (!game.play_view()->on_action(game)) {
            play_local::open_return_menu_confirmation(game, frame);
        }
    }
}
} // namespace

/// Drops the confirmation without waiting for its fade: every path that leaves
/// the play screen ends here, so a half faded panel cannot reappear over the
/// next recording the player opens.
/// @param game Game services supplying state, settings and engine handles.
void play_view::close_return_menu_confirmation(core::game &game) {
    game.return_menu_confirm_open() = false;
    game.return_menu_confirm_alpha() = 0.0F;
}

void play_view::draw_play_loading(frame &frame) {
    frame.surfaces().draw().fill(frame.metrics().viewport(),
                                 engine::ui::theme::backdrop);

    screen_helpers::label(
        frame,
        {
            .x = 0.0F,
            .y = (static_cast<float>(frame.metrics().dp_height()) * 0.5F) -
                 20.0F,
            .w = static_cast<float>(frame.metrics().dp_width()),
            .h = 40.0F,
        },
        engine::i18n::tr(engine::i18n::key::loadingTitle), 20,
        engine::ui::theme::secondary, engine::ui::text_align::Center);

    frame.focus().set_blocked(true);
}

void play_view::send_play_chat(core::game &game) {
    play_view &state = *this;
    play::driver *driver = game.active_play_driver();

    if (driver == nullptr || play_chat_blocked(state) || state.chat().empty() ||
        engine::core::utf8_count(state.chat()) > play_chat_max_characters ||
        !driver->can_speak()) {
        return;
    }

    driver->submit_chat(state.chat(), state.tone());
    state.chat().clear();
}

void play_view::begin_play_frame(core::game &game, frame &frame) {
    play_view &state = *this;
    play::room *room = game.active_play_room();
    const bool script_active = room->script.active;
    const bool room_admin = room->admin_logged;

    // A playback strips every layer and any half-typed line from the room's
    // players, because the script owns the room until it ends.
    if (script_active && !state.script_was_active()) {
        game.close_play_layers();
        state.chat().clear();
        play_local::clear_text_focus(frame);

        // An admin keeps its play-script window over the cinematic, so it can
        // stop the playback early; every other panel and menu stays gone.
        play::driver *active = game.active_play_driver();

        play::room_driver *driver =
            active != nullptr ? active->as_room_driver() : nullptr;

        if (driver != nullptr && driver->script_available() && room_admin) {
            state.script_open() = true;
        }
    }

    state.script_was_active() = script_active;

    state.update(frame.metrics().dt());
}

void play_view::draw_play_frame_layers(core::game &game, frame &frame,
                                       bool blocked, bool script_active) {
    play_view &state = *this;

    const auto confirmation_visible = [&game] {
        return game.return_menu_confirm_open() ||
               game.return_menu_confirm_alpha() > 0.0F;
    };

    if (game.return_menu_confirm_open()) {
        game.close_play_layers();
        play_local::clear_text_focus(frame);
    }

    if (game.active_play_room() != nullptr) {
        std::optional<input_block> guard;

        if (confirmation_visible()) {
            guard.emplace(frame);
        }

        state.draw_play_stage(game, frame);
        state.draw_items_showcase(game, frame);
        state.draw_play_menus(game, frame);
    }

    if (game.return_menu_confirm_open()) {
        game.close_play_layers();
        play_local::clear_text_focus(frame);
    }

    if (game.active_play_room() != nullptr) {
        std::optional<input_block> guard;

        if (confirmation_visible()) {
            guard.emplace(frame);
        }

        state.draw_play_panels(game, frame);
    }

    state.draw_play_notices(game, frame);

    play::driver *driver = game.active_play_driver();

    if (!confirmation_visible() && !blocked && !script_active &&
        !play_chat_blocked(state) && driver != nullptr && driver->can_speak() &&
        enter_pressed(frame)) {
        state.send_play_chat(game);
    }

    if (confirmation_visible()) {
        frame.deferred().queue_popup(
            [&game, &frame,
             interactive = game.return_menu_confirm_open() && !blocked] {
                play_local::draw_return_menu_confirmation(game, frame,
                                                          interactive);
            });
    }
}

void play_view::draw(core::game &game) {
    frame &frame = game.ui()->frame();
    play_view &state = *this;

    begin_play_frame(game, frame);

    std::optional<input_block> scene_guard;

    if (state.transition().phase != play_scene_fade::None) {
        scene_guard.emplace(frame);
    }

    const bool blocked = navigation_blocked(game, frame);

    play_local::handle_play_keys(game, frame, blocked);

    draw_play_frame_layers(game, frame, blocked,
                           game.active_play_room()->script.active);
}
} // namespace manotete::game::ui
