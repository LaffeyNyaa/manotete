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
#include "manotete/game/core/state.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/play/room.h"
#include "manotete/game/play/rules.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screens.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
constexpr float return_menu_confirm_speed = 5.0F;

bool consume_enter(frame_state &frame) {
    const bool enter = frame.consume_key(SDLK_RETURN);
    const bool keypad_enter = frame.consume_key(SDLK_KP_ENTER);
    return enter || keypad_enter;
}

bool overlay_layer_visible(const core::state &game) {
    if (overlay_blocking(game) ||
        game.package_modal_active != core::package_modal::None) {
        return true;
    }

    return game.overlays != nullptr &&
           (game.overlays->busy.visible() || game.overlays->error.visible());
}

bool native_dialog_open(const core::state &game) {
    if (game.dialog_mutex == nullptr) {
        return false;
    }

    SDL_LockMutex(game.dialog_mutex);
    const bool open = game.dialog_type != core::dialog_kind::None;
    SDL_UnlockMutex(game.dialog_mutex);

    return open;
}

bool navigation_blocked(const core::state &game, const frame_state &frame) {
    return frame.blocked || native_dialog_open(game) ||
           overlay_layer_visible(game);
}

bool handle_escape(core::state &game) {
    if (game.play_view == nullptr) {
        return false;
    }

    play_state &state = *game.play_view;

    play::room *escape_room = core::active_play_room(game);

    // An admin's playback owns the room until it ends, so Escape must not hide
    // the window that carries its Stop control; it still folds an expanded
    // option panel first, the way it does everywhere else. Every other player
    // keeps the ordinary Escape path that opens the return-to-menu prompt.
    if (state.script_open && escape_room != nullptr &&
        escape_room->admin_logged && escape_room->script.active) {
        if (state.script_teleport_dropdown_open) {
            state.script_teleport_dropdown_open = false;
        }

        return true;
    }

    // An expanded option panel is the topmost layer of its dialog, so Escape
    // folds it instead of closing the dialog behind it.
    if (state.script_add_open && state.script_dropdown_open) {
        state.script_dropdown_open = false;
        return true;
    }

    if (state.script_open && state.script_teleport_dropdown_open) {
        state.script_teleport_dropdown_open = false;
        return true;
    }

    if (state.script_add_open) {
        state.script_add_open = false;
        state.script_add_choice.clear();
        state.script_dropdown_open = false;
        state.script_library_options.reset();
        return true;
    }

    if (state.script_delete_open) {
        state.script_delete_open = false;
        return true;
    }

    if (state.script_open) {
        state.script_open = false;
        state.script_teleport_dropdown_open = false;
        return true;
    }

    if (state.bots_add_open) {
        state.bots_add_open = false;
        return true;
    }

    if (state.bots_open) {
        state.bots_open = false;
        return true;
    }

    if (state.admin_modal_open) {
        state.admin_modal_open = false;
        state.admin_password.clear();
        return true;
    }

    if (state.kick_modal_open) {
        state.kick_modal_open = false;
        return true;
    }

    if (state.broadcast_modal_open) {
        state.broadcast_modal_open = false;
        state.broadcast_text.clear();
        return true;
    }

    if (play_menu_open(state)) {
        play::close_menus(state);
        return true;
    }

    return play::close_layers(game);
}

void open_return_menu_confirmation(core::state &game, frame_state &frame) {
    if (core::active_play_room(game) == nullptr) {
        return;
    }

    play::close_layers(game);
    game.return_menu_confirm_open = true;
    frame.focus_id = 0;
    frame.text_focus_id = 0;
}

/// Drops the confirmation without waiting for its fade: every path that leaves
/// the play screen ends here, so a half faded panel cannot reappear over the
/// next recording the player opens.
void close_return_menu_confirmation(core::state &game) {
    game.return_menu_confirm_open = false;
    game.return_menu_confirm_alpha = 0.0F;
}

void clear_text_focus(frame_state &frame) {
    frame.focus_id = 0;
    frame.text_focus_id = 0;
}

void leave_play(core::state &game) {
    if (game.active_driver != nullptr) {
        game.active_driver->stop_history_voice();
    }

    if (game.playback != nullptr) {
        core::stop_recording_playback(game);
        core::set_screen(game, core::screen::RecordingManager);
        return;
    }

    core::set_screen(game, core::screen::Menu);
}

void draw_return_menu_confirmation(core::state &game, frame_state &frame,
                                   bool interactive) {
    const float target = game.return_menu_confirm_open ? 1.0F : 0.0F;
    const float step = frame.dt * return_menu_confirm_speed;

    if (game.return_menu_confirm_alpha < target) {
        game.return_menu_confirm_alpha =
            std::min(target, game.return_menu_confirm_alpha + step);
    } else if (game.return_menu_confirm_alpha > target) {
        game.return_menu_confirm_alpha =
            std::max(target, game.return_menu_confirm_alpha - step);
    }

    if (game.return_menu_confirm_alpha <= 0.0F || overlay_layer_visible(game)) {
        return;
    }

    const bool replay = game.playback != nullptr;

    const std::string_view title =
        engine::i18n::tr(replay ? engine::i18n::key::playReplayReturnTitle
                                : engine::i18n::key::playReturnMenuTitle);

    const std::string_view text =
        engine::i18n::tr(replay ? engine::i18n::key::playReplayReturnConfirm
                                : engine::i18n::key::playReturnMenuConfirm);

    const std::string_view confirm =
        engine::i18n::tr(replay ? engine::i18n::key::commonConfirm
                                : engine::i18n::key::commonBackToMenu);

    const card_dialog_action action =
        draw_package_modal(frame, game.return_menu_confirm_alpha,
                           interactive && game.return_menu_confirm_open, title,
                           text, confirm, true);

    if (!interactive) {
        return;
    }

    if (action == card_dialog_action::Confirm) {
        close_return_menu_confirmation(game);
        clear_text_focus(frame);
        leave_play(game);
    } else if (action == card_dialog_action::Cancel) {
        game.return_menu_confirm_open = false;
        clear_text_focus(frame);
    }
}

void draw_play_loading(frame_state &frame) {
    frame.draw->fill(frame.viewport, engine::ui::theme::backdrop);

    label(frame,
          {
              .x = 0.0F,
              .y = (static_cast<float>(frame.dp_height) * 0.5F) - 20.0F,
              .w = static_cast<float>(frame.dp_width),
              .h = 40.0F,
          },
          engine::i18n::tr(engine::i18n::key::loadingTitle), 20,
          engine::ui::theme::secondary, engine::ui::text_align::Center);

    frame.blocked = true;
}

/// Escape closes the confirmation, then focus, then layers; Enter inside the
/// confirmation leaves the game.
void handle_play_keys(core::state &game, frame_state &frame, bool blocked) {
    const bool confirmation_visible =
        game.return_menu_confirm_open || game.return_menu_confirm_alpha > 0.0F;

    if (!blocked && game.return_menu_confirm_open) {
        if (consume_escape(frame)) {
            game.return_menu_confirm_open = false;
            clear_text_focus(frame);
        }

        if (game.return_menu_confirm_open && consume_enter(frame)) {
            close_return_menu_confirmation(game);
            clear_text_focus(frame);
            leave_play(game);
        }
    } else if (!blocked && !confirmation_visible && consume_escape(frame)) {
        if (frame.text_focus_id != 0 ||
            frame.focus_id == widget_key("play-chat")) {
            clear_text_focus(frame);
        } else if (!handle_escape(game)) {
            open_return_menu_confirmation(game, frame);
        }
    }
}
} // namespace

void send_play_chat(core::state &game, play_state &state) {
    play::driver *driver = core::active_play_driver(game);

    if (driver == nullptr || play_chat_blocked(state) || state.chat.empty() ||
        engine::core::utf8_count(state.chat) > play_chat_max_characters ||
        !driver->can_speak()) {
        return;
    }

    driver->submit_chat(state.chat, state.tone);
    state.chat.clear();
}

void draw_play(core::state &game) {
    if (!core::play_screen_active(game) || game.ui == nullptr) {
        close_return_menu_confirmation(game);
        return;
    }

    frame_state &frame = game.ui->frame();

    if (game.play_loading) {
        draw_play_loading(frame);
        return;
    }

    if (core::active_play_room(game) == nullptr) {
        close_return_menu_confirmation(game);
        return;
    }

    if (game.pending_screen != game.current_screen) {
        close_return_menu_confirmation(game);
    }

    if (game.play_view == nullptr) {
        game.play_view = std::make_unique<play_state>();
    }

    play_state &state = *game.play_view;

    // A playback strips every layer and any half-typed line from the room's
    // players, because the script owns the room until it ends.
    play::room *room = core::active_play_room(game);
    const bool script_active = room->script.active;
    const bool room_admin = room->admin_logged;

    if (script_active && !state.script_was_active) {
        play::close_layers(game);
        state.chat.clear();
        clear_text_focus(frame);

        // An admin keeps its play-script window over the cinematic, so it can
        // stop the playback early; every other panel and menu stays gone.
        play::driver *driver = core::active_play_driver(game);

        if (driver != nullptr && driver->script_available() && room_admin) {
            state.script_open = true;
        }
    }

    state.script_was_active = script_active;

    const auto confirmation_visible = [&game] {
        return game.return_menu_confirm_open ||
               game.return_menu_confirm_alpha > 0.0F;
    };

    std::optional<input_block> scene_guard;

    if (state.transition.phase != play_scene_fade::None) {
        scene_guard.emplace(frame);
    }

    const bool blocked = navigation_blocked(game, frame);

    handle_play_keys(game, frame, blocked);

    if (game.return_menu_confirm_open) {
        play::close_layers(game);
        clear_text_focus(frame);
    }

    if (core::active_play_room(game) == nullptr) {
        return;
    }

    {
        std::optional<input_block> guard;

        if (confirmation_visible()) {
            guard.emplace(frame);
        }

        draw_play_stage(game, frame, state);
        draw_play_menus(game, frame, state);
    }

    if (game.return_menu_confirm_open) {
        play::close_layers(game);
        clear_text_focus(frame);
    }

    if (core::active_play_room(game) == nullptr) {
        return;
    }

    {
        std::optional<input_block> guard;

        if (confirmation_visible()) {
            guard.emplace(frame);
        }

        draw_play_panels(game, frame, state);
    }

    draw_play_notices(game, frame, state);

    play::driver *driver = core::active_play_driver(game);

    if (!confirmation_visible() && !blocked && !script_active &&
        !play_chat_blocked(state) && driver != nullptr && driver->can_speak() &&
        enter_pressed(frame)) {
        send_play_chat(game, state);
    }

    if (confirmation_visible()) {
        frame.popups.emplace_back(
            [&game, &frame,
             interactive = game.return_menu_confirm_open && !blocked] {
                draw_return_menu_confirmation(game, frame, interactive);
            });
    }
}
} // namespace manotete::game::ui
