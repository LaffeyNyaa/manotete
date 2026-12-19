#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>

#include <SDL3/SDL.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/state.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/play/rules.h"
#include "manotete/game/ui/dialogue.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screens.h"
#include "manotete/game/ui/state.h"
#include "manotete/game/ui/text_shadow.h"

namespace manotete::game::ui {
namespace {
using engine::ui::button_style;
using engine::ui::text_align;
using engine::ui::text_style;

constexpr float hud_side = 24.0F;
constexpr float hud_top = 18.0F;
constexpr float hud_height = 34.0F;
constexpr float hud_gap = 8.0F;
constexpr float hud_action_gap = 6.0F;
constexpr float hud_action_floor = 116.0F;
constexpr float hud_top_minimum = 124.0F;
constexpr float time_shadow_alpha = 0.55F;

/// The HUD sits over the played stage, so its buttons keep a see-through face
/// at a constant share while the border and label stay solid.
constexpr float hud_face_alpha = 0.5F;

button_style hud_button_style() {
    button_style style;
    style.font_size = engine::ui::theme::small_size;
    style.face_alpha = hud_face_alpha;
    return style;
}

/// The two clock readings the timeline caption renders. Bundled so the seconds
/// can never land in the duration's slot.
struct timeline_marks {
    double position = 0.0;
    double duration = 0.0;
};

/// The replay clock moves one integer step per second at most, so the formatted
/// caption waits behind the two integers and the language it renders.
struct timeline_caption {
    static timeline_caption &instance() {
        static timeline_caption caption;
        return caption;
    }

    const std::string &text(timeline_marks marks) {
        const int shown_position = static_cast<int>(marks.position);
        const int shown_duration = static_cast<int>(marks.duration);
        const std::string_view code = engine::i18n::language();

        if (shown_position != position || shown_duration != duration ||
            code != lang_code) {
            position = shown_position;
            duration = shown_duration;
            lang_code = std::string(code);

            label_text = engine::i18n::format(engine::i18n::key::playTimeline,
                                              shown_position, shown_duration);
        }

        return label_text;
    }

    std::optional<int> position;
    std::optional<int> duration;
    std::string lang_code;
    std::string label_text;
};

/// Measures the fixed HUD labels once per play session, so the frame pass does
/// not measure seven unchanged labels every frame.
void measure_hud(core::state &game, frame_state &frame, play_state &state) {
    if (state.hud_measured) {
        return;
    }

    const bool replay = game.playback != nullptr;

    state.hud.back =
        std::max(hud_top_minimum,
                 button_width(frame,
                              engine::i18n::tr(
                                  replay ? engine::i18n::key::commonBack
                                         : engine::i18n::key::commonBackToMenu),
                              {.size = engine::ui::theme::small_size}));

    state.hud.admin = std::max(
        hud_top_minimum,
        button_width(frame, engine::i18n::tr(engine::i18n::key::adminPanel),
                     {.size = engine::ui::theme::small_size}));

    const std::array<std::string_view, 5> actions{
        engine::i18n::tr(engine::i18n::key::playButtonServer),
        engine::i18n::tr(engine::i18n::key::playButtonCharacters),
        engine::i18n::tr(engine::i18n::key::playButtonHistory),
        engine::i18n::tr(core::active_play_driver(game)->observer_mode()
                             ? engine::i18n::key::playButtonTeleport
                             : engine::i18n::key::playButtonStanding),
        engine::i18n::tr(engine::i18n::key::playButtonMove),
    };

    // These five panel toggles are a shared-width exception group: they all
    // take the widest current-language label (never below the floor), so the
    // row reads as one even band instead of five ragged widths, and it folds to
    // fewer per row when the grown group no longer fits the dialog.
    const float widest = std::ranges::max(
        actions | std::views::transform([&frame](std::string_view label) {
            return button_width(frame, label,
                                {.size = engine::ui::theme::small_size});
        }));

    state.hud.actions.fill(std::max(hud_action_floor, widest));

    state.hud.pause.at(0) = std::max(
        hud_height * 2.0F,
        button_width(frame,
                     engine::i18n::tr(engine::i18n::key::playButtonPause),
                     {.size = engine::ui::theme::small_size}));

    state.hud.pause.at(1) = std::max(
        hud_height * 2.0F,
        button_width(frame,
                     engine::i18n::tr(engine::i18n::key::playButtonResume),
                     {.size = engine::ui::theme::small_size}));

    state.hud_measured = true;
}

/// Which row of the action stack each button sits in, and how many rows the
/// stack needs: the row is right-aligned above the dialog box and can only grow
/// left to the screen's own margin, so a button that would pass it starts a row
/// of its own rather than sliding out of reach.
struct hud_action_rows {
    std::array<int, 5> row{};
    int count = 1;
};

hud_action_rows stack_hud_actions(const play_state &state, float available) {
    hud_action_rows rows;

    float run = state.hud.actions.at(0);

    for (std::size_t index = 1; index < rows.row.size(); ++index) {
        const float width = state.hud.actions.at(index);

        if (run + hud_action_gap + width > available) {
            rows.count += 1;
            run = width;
        } else {
            run += hud_action_gap + width;
        }

        rows.row.at(index) = rows.count - 1;
    }

    return rows;
}

/// Where each action button starts: its row's widths summed and right-aligned
/// to the dialog box, then walked off left to right.
std::array<float, 5> hud_action_lefts(const play_state &state,
                                      const hud_action_rows &rows,
                                      float right) {
    std::array<float, 5> lefts{};

    for (int row = 0; row < rows.count; ++row) {
        float run = 0.0F;
        int items = 0;

        for (std::size_t index = 0; index < rows.row.size(); ++index) {
            if (rows.row.at(index) != row) {
                continue;
            }

            run += state.hud.actions.at(index);
            items += 1;
        }

        float x =
            right - run - (hud_action_gap * static_cast<float>(items - 1));

        for (std::size_t index = 0; index < rows.row.size(); ++index) {
            if (rows.row.at(index) != row) {
                continue;
            }

            lefts.at(index) = x;

            x += state.hud.actions.at(index) + hud_action_gap;
        }
    }

    return lefts;
}

/// The playback row: pause toggle, a seekable progress bar and the clock.
void draw_replay_timeline(core::state &game, frame_state &frame,
                          play_state &state, const rect &dialog_box,
                          float actions_top) {
    const float timeline_row_height = 30.0F;
    const float timeline_top = actions_top - hud_gap - timeline_row_height;

    const rect row{
        .x = dialog_box.x,
        .y = timeline_top,
        .w = dialog_box.w,
        .h = timeline_row_height,
    };

    const std::string_view pause_label =
        game.play_paused ? engine::i18n::tr(engine::i18n::key::playButtonResume)
                         : engine::i18n::tr(engine::i18n::key::playButtonPause);

    const float pause_width = state.hud.pause.at(game.play_paused ? 1 : 0);

    button_style pause_style;
    pause_style.font_size = engine::ui::theme::small_size;
    pause_style.face_alpha = hud_face_alpha;

    if (engine::ui::button(
            frame, widget_key("play-pause"),
            {.x = row.x, .y = row.y, .w = pause_width, .h = row.h}, pause_label,
            pause_style)) {
        core::request_replay_pause_toggle(game);
    }

    const float time_width = 150.0F;

    const rect bar{
        .x = row.x + pause_width + hud_gap,
        .y = row.y + (row.h * 0.5F) - 4.0F,
        .w = std::max(1.0F, row.w - pause_width - time_width - hud_gap * 2.0F),
        .h = 8.0F,
    };

    const double duration = game.play_duration;

    const double shown =
        std::clamp(state.timeline_dragging ? 0.0 : game.play_position, 0.0,
                   duration > 0.0 ? duration : 0.0);

    const float fraction =
        duration > 0.0 ? static_cast<float>(shown / duration) : 0.0F;

    const widget_id timeline_id = widget_key("play-timeline");

    // The seek latch is the bar's pressed state, so its blue lifts toward the
    // hover step through the widget's own glide instead of swapping on the
    // frame the grab begins.
    engine::ui::widget_state &timeline = frame.state(timeline_id);

    frame.approach(timeline.press,
                   engine::ui::glide{
                       .target = state.timeline_dragging ? 1.0F : 0.0F,
                       .speed = engine::ui::widget_detail::press_speed,
                   });

    const engine::ui::color meter =
        engine::ui::mix(engine::ui::theme::blue, engine::ui::theme::blue_hover,
                        std::clamp(timeline.press, 0.0F, 1.0F));

    frame.draw->fill_rounded(bar, engine::ui::theme::control,
                             engine::ui::uniform_corners(4.0F));

    if (fraction > 0.0F) {
        frame.draw->fill_rounded(
            {
                .x = bar.x,
                .y = bar.y,
                .w = std::max(2.0F, bar.w * fraction),
                .h = bar.h,
            },
            meter, engine::ui::uniform_corners(4.0F));
    }

    // The painted bar is only 8dp tall, which a fingertip never lands on, so
    // the area that starts a seek is the row's own height while the bar keeps
    // its authored look.
    const float seek_height = std::max(32.0F, row.h);

    const rect seek_area{
        .x = bar.x,
        .y = bar.y + (bar.h * 0.5F) - (seek_height * 0.5F),
        .w = bar.w,
        .h = seek_height,
    };

    const bool hot = frame.hot(seek_area);

    if (hot && frame.mouse_pressed && frame.pressed_id == 0) {
        frame.pressed_id = timeline_id;
        state.timeline_dragging = true;
        state.timeline_was_paused = game.play_paused;

        if (!game.play_paused) {
            core::request_replay_pause_toggle(game);
        }
    }

    if (state.timeline_dragging) {
        const float pointer_fraction = std::clamp(
            (frame.mouse.x - bar.x) / std::max(1.0F, bar.w), 0.0F, 1.0F);

        frame.draw->fill_rounded(
            {
                .x = bar.x,
                .y = bar.y,
                .w = std::max(2.0F, bar.w * pointer_fraction),
                .h = bar.h,
            },
            meter, engine::ui::uniform_corners(4.0F));

        core::request_replay_seek(game, static_cast<double>(pointer_fraction) *
                                            duration);

        // The finger belongs to the seek until it lifts, so the dialogue the
        // timeline sits above refuses its own one-finger drag for the gesture.
        frame.touch_capture = timeline_id;

        if (!engine::ui::widget_detail::pointer_held(frame)) {
            state.timeline_dragging = false;

            if (!state.timeline_was_paused && game.play_paused) {
                core::request_replay_pause_toggle(game);
            }
        }
    }

    const std::string &time_text = timeline_caption::instance().text({
        .position = game.play_position,
        .duration = duration,
    });

    text_style time_style;
    time_style.size = engine::ui::theme::small_size;
    time_style.tint = engine::ui::theme::secondary;
    time_style.align = text_align::Right;
    time_style.line_height = row.h;

    const rect time_box{
        .x = row.right() - time_width,
        .y = row.y,
        .w = time_width,
        .h = row.h,
    };

    draw_text_shadow(frame, time_text, time_box, time_style, time_shadow_alpha);

    frame.text->draw(*frame.draw, time_text, time_box, time_style);
}

void draw_hud(core::state &game, frame_state &frame, play_state &state) {
    const bool replay = game.playback != nullptr;
    const bool observer = core::active_play_driver(game)->observer_mode();

    measure_hud(game, frame, state);

    const std::string_view back =
        engine::i18n::tr(replay ? engine::i18n::key::commonBack
                                : engine::i18n::key::commonBackToMenu);

    const rect back_box{
        .x = hud_side,
        .y = hud_top,
        .w = state.hud.back,
        .h = hud_height,
    };

    if (engine::ui::button(frame, widget_key("play-back"), back_box, back,
                           hud_button_style())) {
        play::close_menus(state);
        game.return_menu_confirm_open = true;
    }

    if (core::active_play_driver(game)->admin_available()) {
        const rect admin_box{
            .x = back_box.right() + hud_gap,
            .y = hud_top,
            .w = state.hud.admin,
            .h = hud_height,
        };

        const std::string_view admin =
            engine::i18n::tr(engine::i18n::key::adminPanel);

        if (engine::ui::button(frame, widget_key("play-admin"), admin_box,
                               admin, hud_button_style())) {
            play::close_menus(state);
            state.admin_open = true;
        }
    }

    enum class action_kind : std::uint8_t {
        Server,
        Characters,
        History,
        Stand,
        Teleport,
        Move,
    };

    struct hud_action {
        action_kind kind;
        std::string_view id;
        std::string_view key;
    };

    const std::array<hud_action, 5> actions = {
        hud_action{.kind = action_kind::Server,
                   .id = "play-server",
                   .key = engine::i18n::key::playButtonServer,},
        hud_action{.kind = action_kind::Characters,
                   .id = "play-characters",
                   .key = engine::i18n::key::playButtonCharacters,},
        hud_action{.kind = action_kind::History,
                   .id = "play-history",
                   .key = engine::i18n::key::playButtonHistory,},
        observer ? hud_action{.kind = action_kind::Teleport,
                              .id = "play-teleport",
                              .key = engine::i18n::key::playButtonTeleport,}
                 : hud_action{.kind = action_kind::Stand,
                              .id = "play-stand",
                              .key = engine::i18n::key::playButtonStanding,},
        hud_action{.kind = action_kind::Move,
                   .id = "play-move",
                   .key = engine::i18n::key::playButtonMove,},};

    const rect dialog_box = play_dialogue_box(frame);

    // The row hangs from the dialog's right edge and can only grow left to the
    // screen's own margin, so a button that would pass it takes a row above
    // instead of an unreachable place off screen.
    const float available = dialog_box.right() - hud_side;

    const hud_action_rows rows = stack_hud_actions(state, available);

    const std::array<float, 5> lefts =
        hud_action_lefts(state, rows, dialog_box.right());

    const float pitch_y = hud_height + hud_action_gap;

    const float rows_top = dialog_box.y - play_dialogue_top_gap - hud_height -
                           ((static_cast<float>(rows.count) - 1.0F) * pitch_y);

    // The stack grows upward from the row nearest the dialog and stops short
    // of the Back button rather than climbing over it.
    const float first_row_y =
        std::max(hud_top + hud_height + hud_gap, rows_top);

    for (std::size_t index = 0; index < actions.size(); ++index) {
        const hud_action &action = actions.at(index);

        const rect box{
            .x = lefts.at(index),
            .y = first_row_y +
                 (static_cast<float>(rows.row.at(index)) * pitch_y),
            .w = state.hud.actions.at(index),
            .h = hud_height,
        };

        if (engine::ui::button(frame, widget_key(action.id), box,
                               engine::i18n::tr(action.key),
                               hud_button_style())) {
            play::close_menus(state);

            switch (action.kind) {
            case action_kind::Server:
                state.server_open = true;
                break;
            case action_kind::Characters:
                state.characters_open = true;
                break;
            case action_kind::History:
                state.history_open = true;
                break;
            case action_kind::Stand:
                state.stand_menu_open = true;
                break;
            case action_kind::Teleport:
                state.teleport_menu_open = true;
                break;
            case action_kind::Move:
                state.move_menu_open = true;
                break;
            }
        }
    }

    if (replay) {
        draw_replay_timeline(game, frame, state, dialog_box, first_row_y);
    }
}
} // namespace

void draw_play_menus(core::state &game, frame_state &frame, play_state &state) {
    if (core::active_play_room(game) == nullptr) {
        return;
    }

    // A playback takes every control away from the players: the menus, the
    // chat row and the status line wait for the script to end. The dialog box
    // draws the observer way and so takes no pointer input by itself, yet it
    // must keep its scroll, so a long line stays readable past the fixed
    // height.
    if (core::active_play_room(game)->script.active) {
        play::close_menus(state);
        draw_play_dialog(game, frame, state);
        return;
    }

    {
        std::optional<input_block> guard;

        if (play_layers_visible(state)) {
            guard.emplace(frame);
        }

        draw_play_dialog(game, frame, state);

        if (!play_chat_blocked(state)) {
            draw_hud(game, frame, state);
        }
    }

    draw_play_status(game, frame, state);
    draw_play_options(game, frame, state);
}
} // namespace manotete::game::ui
