#include <optional>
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
#include "manotete/game/ui/input_block.h"
#include "manotete/game/ui/play_navigation.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screens.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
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
           detail::play_navigation::overlay_visible(game);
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
        detail::play_navigation::clear_text_focus(frame);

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

    const auto drop_layers = [&game, &frame] {
        if (game.return_menu_confirm_open()) {
            game.close_play_layers();
            detail::play_navigation::clear_text_focus(frame);
        }
    };

    drop_layers();

    if (game.active_play_room() != nullptr) {
        std::optional<input_block> guard;

        if (confirmation_visible()) {
            guard.emplace(frame);
        }

        state.draw_play_stage(game, frame);
        state.draw_items_showcase(game, frame);
        state.draw_play_menus(game, frame);
    }

    drop_layers();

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
                detail::play_navigation::draw_return_confirmation(game, frame,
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

    detail::play_navigation::handle_keys(game, frame, blocked);

    draw_play_frame_layers(game, frame, blocked,
                           game.active_play_room()->script.active);
}
} // namespace manotete::game::ui
