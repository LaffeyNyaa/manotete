#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/item/item.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/play/room_driver.h"
#include "manotete/game/ui/label_cache.h"
#include "manotete/game/ui/play_layout.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/play_view.h"
#include "manotete/game/ui/text_shadow.h"

namespace manotete::game::ui {
using engine::ui::button_style;

namespace {
constexpr float hud_side = 24.0F;
constexpr float hud_top = 18.0F;
constexpr float hud_height = 34.0F;
constexpr float hud_gap = 8.0F;
constexpr float hud_action_gap = 6.0F;
constexpr float hud_action_floor = 116.0F;
constexpr float hud_top_minimum = 124.0F;
constexpr float time_shadow_alpha = 0.55F;

/// One Search holds its button disabled this long, so the local press cannot
/// outrun the server's own answer; the server still enforces its own cooldown.
constexpr float item_search_cooldown_seconds = 5.0F;

/// The HUD sits over the played stage, so its buttons keep a see-through face
/// at a constant share while the border and label stay solid.
constexpr float hud_face_alpha = 0.5F;

button_style hud_button_style() {
    button_style style;
    style.font_size = engine::ui::theme::small_size;
    style.face_alpha = hud_face_alpha;
    return style;
}

/// Which action slots a room draws, in the fixed action order: the items pair
/// is hidden in a replay and for an observer, and its slots then take no width.
std::array<bool, 7> hud_action_visibility(bool items_shown) {
    return {true, true, true, items_shown, items_shown, true, true};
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

        std::uint64_t key =
            label_key_text(label_key_seed(), engine::i18n::locale::language());

        key = label_key_value(key, static_cast<std::uint64_t>(shown_position));
        key = label_key_value(key, static_cast<std::uint64_t>(shown_duration));

        if (!cache.matches(key)) {
            cache.store(key,
                        engine::i18n::format(engine::i18n::key::playTimeline,
                                             shown_position, shown_duration));
        }

        return cache.text();
    }

    label_cache cache;
};
} // namespace

/// Measures the fixed HUD labels once per play session, so the frame pass does
/// not measure seven unchanged labels every frame.
/// @param game Game services supplying state, settings and engine handles.
/// @param frame Current UI frame whose surface draws the widgets.
/// @throws std::exception when a called operation fails or allocates.
void play_view::measure_hud(core::game &game, frame &frame) {
    play_view &state = *this;

    if (state.hud_measured()) {
        return;
    }

    const bool replay = game.recordings().playback() != nullptr;

    state.hud().back =
        std::max(hud_top_minimum,
                 button_width(frame,
                              engine::i18n::tr(
                                  replay ? engine::i18n::key::commonBack
                                         : engine::i18n::key::commonBackToMenu),
                              {.size = engine::ui::theme::small_size}));

    state.hud().admin = std::max(
        hud_top_minimum,
        button_width(frame, engine::i18n::tr(engine::i18n::key::adminPanel),
                     {.size = engine::ui::theme::small_size}));

    const std::array<std::string_view, 7> actions{
        engine::i18n::tr(engine::i18n::key::playButtonServer),
        engine::i18n::tr(engine::i18n::key::playButtonCharacters),
        engine::i18n::tr(engine::i18n::key::playButtonHistory),
        engine::i18n::tr(engine::i18n::key::playButtonSearch),
        engine::i18n::tr(engine::i18n::key::playButtonBackpack),
        engine::i18n::tr(game.active_play_driver()->observer_mode()
                             ? engine::i18n::key::playButtonTeleport
                             : engine::i18n::key::playButtonStanding),
        engine::i18n::tr(engine::i18n::key::playButtonMove),
    };

    const bool items_shown =
        !replay && !game.active_play_driver()->observer_mode();

    const std::array<bool, 7> shown{
        true, true, true, items_shown, items_shown, true, true,
    };

    // These panel toggles are a shared-width exception group: they all take the
    // widest current-language label (never below the floor), so the row reads
    // as one even band instead of ragged widths, and it folds to fewer per row
    // when the grown group no longer fits the dialog. A hidden button never
    // widens the band, and its own slot carries no width at all.
    float widest = 0.0F;

    for (std::size_t index = 0; index < actions.size(); ++index) {
        if (!shown.at(index)) {
            continue;
        }

        widest = std::max(
            widest, button_width(frame, actions.at(index),
                                 {.size = engine::ui::theme::small_size}));
    }

    state.hud().actions.fill(std::max(hud_action_floor, widest));

    state.hud().pause.at(0) = std::max(
        hud_height * 2.0F,
        button_width(frame,
                     engine::i18n::tr(engine::i18n::key::playButtonPause),
                     {.size = engine::ui::theme::small_size}));

    state.hud().pause.at(1) = std::max(
        hud_height * 2.0F,
        button_width(frame,
                     engine::i18n::tr(engine::i18n::key::playButtonResume),
                     {.size = engine::ui::theme::small_size}));

    state.hud_measured() = true;
}

/// Which row of the action stack each button sits in, and how many rows the
/// stack needs: the row is right-aligned above the dialog box and can only grow
/// left to the screen's own margin, so a button that would pass it starts a row
/// of its own rather than sliding out of reach.
/// @param state Read-only state consulted for this frame.
/// @param shown Which slots are drawn; a hidden slot takes no width or gap.
/// @param available Scalar value in available, in the units of the surrounding
/// layout.
hud_action_rows stack_hud_actions(const play_view &state,
                                  const std::array<bool, 7> &shown,
                                  float available) {
    hud_action_rows rows;

    float run = 0.0F;
    int current = 0;
    bool started = false;

    for (std::size_t index = 0; index < rows.row.size(); ++index) {
        rows.row.at(index) = current;

        if (!shown.at(index)) {
            continue;
        }

        const float width = state.hud().actions.at(index);

        if (!started) {
            run = width;
            started = true;
            continue;
        }

        if (run + hud_action_gap + width > available) {
            current += 1;
            run = width;
            rows.row.at(index) = current;
        } else {
            run += hud_action_gap + width;
        }
    }

    rows.count = current + 1;

    return rows;
}

/// Where each action button starts: its row's widths summed and right-aligned
/// to the dialog box, then walked off left to right.
/// @param state Read-only state consulted for this frame.
/// @param shown Which slots are drawn; a hidden slot is skipped like any other
/// button, so the row closes up instead of leaving a gap.
/// @param rows Row rectangles or documents laid out by the call.
/// @param right Right edge in logical pixels.
/// @return The resulting collection, empty when there is nothing to report.
std::array<float, 7> hud_action_lefts(const play_view &state,
                                      const std::array<bool, 7> &shown,
                                      const hud_action_rows &rows,
                                      float right) {
    std::array<float, 7> lefts{};

    for (int row = 0; row < rows.count; ++row) {
        float run = 0.0F;
        int items = 0;

        for (std::size_t index = 0; index < rows.row.size(); ++index) {
            if (!shown.at(index) || rows.row.at(index) != row) {
                continue;
            }

            run += state.hud().actions.at(index);
            items += 1;
        }

        if (items == 0) {
            continue;
        }

        float x =
            right - run - (hud_action_gap * static_cast<float>(items - 1));

        for (std::size_t index = 0; index < rows.row.size(); ++index) {
            if (!shown.at(index) || rows.row.at(index) != row) {
                continue;
            }

            lefts.at(index) = x;

            x += state.hud().actions.at(index) + hud_action_gap;
        }
    }

    return lefts;
}

namespace {
/// Vertical placement and pause-button width of the replay timeline row.
struct timeline_bounds {
    float actions_top = 0.0F;
    float pause_width = 0.0F;
};

replay_timeline_layout layout_timeline(const rect &dialog_box,
                                       const timeline_bounds &bounds,
                                       double duration, float fraction) {
    constexpr float timeline_row_height = 30.0F;
    constexpr float time_width = 150.0F;

    const float timeline_top =
        bounds.actions_top - hud_gap - timeline_row_height;

    const rect row{
        .x = dialog_box.x,
        .y = timeline_top,
        .w = dialog_box.w,
        .h = timeline_row_height,
    };

    const rect bar{
        .x = row.x + bounds.pause_width + hud_gap,
        .y = row.y + (row.h * 0.5F) - 4.0F,
        .w = std::max(1.0F,
                      row.w - bounds.pause_width - time_width - hud_gap * 2.0F),
        .h = 8.0F,
    };

    return {
        .row = row,
        .bar = bar,
        .pause_width = bounds.pause_width,
        .fraction = fraction,
        .duration = duration,
    };
}

/// Frame-drawing and state-mutating helpers for the play view hud module.
struct play_view_hud_local {
    static engine::ui::color timeline_meter(frame &frame, bool dragging);

    static void fill_meter(frame &frame, const rect &bar, float fraction,
                           const engine::ui::color &meter);
};

engine::ui::color play_view_hud_local::timeline_meter(frame &frame,
                                                      bool dragging) {
    const widget_id timeline_id = widget_key("play-timeline");
    engine::ui::widget_state &timeline = frame.state(timeline_id);

    // The seek latch is the bar's pressed state, so its blue lifts toward the
    // hover step through the widget's own glide instead of swapping on the
    // frame the grab begins.
    frame.approach(timeline.press,
                   engine::ui::glide{
                       .target = dragging ? 1.0F : 0.0F,
                       .speed = engine::ui::widget_detail::press_speed,
                   });

    return engine::ui::mix(engine::ui::theme::blue,
                           engine::ui::theme::blue_hover,
                           std::clamp(timeline.press, 0.0F, 1.0F));
}

void play_view_hud_local::fill_meter(frame &frame, const rect &bar,
                                     float fraction,
                                     const engine::ui::color &meter) {
    if (fraction <= 0.0F) {
        return;
    }

    frame.surfaces().draw().fill_rounded(
        {
            .x = bar.x,
            .y = bar.y,
            .w = std::max(2.0F, bar.w * fraction),
            .h = bar.h,
        },
        meter, engine::ui::uniform_corners(4.0F));
}

enum class hud_action_kind : std::uint8_t {
    Server,
    Characters,
    History,
    Search,
    Backpack,
    Stand,
    Teleport,
    Move,
};

struct hud_action {
    hud_action_kind kind;
    std::string_view id;
    std::string_view key;
    bool visible = true;
};

std::array<hud_action, 7> hud_action_specs(bool observer, bool items_shown) {
    return {
        hud_action{.kind = hud_action_kind::Server,
                   .id = "play-server",
                   .key = engine::i18n::key::playButtonServer,},
        hud_action{.kind = hud_action_kind::Characters,
                   .id = "play-characters",
                   .key = engine::i18n::key::playButtonCharacters,},
        hud_action{.kind = hud_action_kind::History,
                   .id = "play-history",
                   .key = engine::i18n::key::playButtonHistory,},
        hud_action{.kind = hud_action_kind::Search,
                   .id = "play-search",
                   .key = engine::i18n::key::playButtonSearch,
                   .visible = items_shown,},
        hud_action{.kind = hud_action_kind::Backpack,
                   .id = "play-backpack",
                   .key = engine::i18n::key::playButtonBackpack,
                   .visible = items_shown,},
        observer ? hud_action{.kind = hud_action_kind::Teleport,
                              .id = "play-teleport",
                              .key = engine::i18n::key::playButtonTeleport,}
                 : hud_action{.kind = hud_action_kind::Stand,
                              .id = "play-stand",
                              .key = engine::i18n::key::playButtonStanding,},
        hud_action{.kind = hud_action_kind::Move,
                   .id = "play-move",
                   .key = engine::i18n::key::playButtonMove,},};
}
} // namespace

void play_view::draw_replay_pause(core::game &game, frame &frame,
                                  const replay_timeline_layout &layout) {
    const bool paused = game.recordings().play_paused();

    const std::string_view pause_label =
        engine::i18n::tr(paused ? engine::i18n::key::playButtonResume
                                : engine::i18n::key::playButtonPause);

    button_style pause_style;
    pause_style.font_size = engine::ui::theme::small_size;
    pause_style.face_alpha = hud_face_alpha;

    if (frame.buttons().button(widget_key("play-pause"),
                               {
                                   .x = layout.row.x,
                                   .y = layout.row.y,
                                   .w = layout.pause_width,
                                   .h = layout.row.h,
                               },
                               pause_label, pause_style)) {
        game.request_replay_pause_toggle();
    }
}

void play_view::draw_replay_meter(core::game &game, frame &frame,
                                  const replay_timeline_layout &layout) {
    play_view &state = *this;
    const rect &row = layout.row;
    const rect &bar = layout.bar;

    const engine::ui::color meter =
        play_view_hud_local::timeline_meter(frame, state.timeline_dragging());

    frame.surfaces().draw().fill_rounded(bar, engine::ui::theme::control,
                                         engine::ui::uniform_corners(4.0F));

    play_view_hud_local::fill_meter(frame, bar, layout.fraction, meter);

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

    const widget_id timeline_id = widget_key("play-timeline");

    if (frame.hot(seek_area) && frame.pointer().buttons().pressed &&
        frame.focus().pressed_id() == 0) {
        frame.focus().set_pressed_id(timeline_id);
        state.timeline_dragging() = true;
        state.timeline_was_paused() = game.recordings().play_paused();

        if (!game.recordings().play_paused()) {
            game.request_replay_pause_toggle();
        }
    }

    if (!state.timeline_dragging()) {
        return;
    }

    const float pointer_fraction =
        std::clamp((frame.pointer().mouse().x - bar.x) / std::max(1.0F, bar.w),
                   0.0F, 1.0F);

    play_view_hud_local::fill_meter(frame, bar, pointer_fraction, meter);

    game.request_replay_seek(static_cast<double>(pointer_fraction) *
                             layout.duration);

    // The finger belongs to the seek until it lifts, so the dialogue the
    // timeline sits above refuses its own one-finger drag for the gesture.
    frame.focus().set_touch_capture(timeline_id);

    if (!frame.buttons().pointer_held()) {
        state.timeline_dragging() = false;

        if (!state.timeline_was_paused() && game.recordings().play_paused()) {
            game.request_replay_pause_toggle();
        }
    }
}

void play_view::draw_replay_clock(core::game &game, frame &frame,
                                  const replay_timeline_layout &layout) {
    constexpr float time_width = 150.0F;
    const rect &row = layout.row;

    const std::string &time_text = timeline_caption::instance().text({
        .position = game.recordings().play_position(),
        .duration = layout.duration,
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

    text_shadow_helpers::draw_text_shadow(frame, time_text, time_box,
                                          time_style, time_shadow_alpha);

    frame.surfaces().text().draw(frame.surfaces().draw(), time_text, time_box,
                                 time_style);
}

/// @param game Game services supplying state, settings and engine handles.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param dialog_box Read-only rect borrowed for the call.
/// @param actions_top Scalar value in actions top, in the units of the
/// surrounding layout.
/// @throws std::bad_alloc when drawing, formatting or allocating state.
void play_view::draw_replay_timeline(core::game &game, frame &frame,
                                     const rect &dialog_box,
                                     float actions_top) {
    play_view &state = *this;
    const double duration = game.recordings().play_duration();

    const double shown = std::clamp(
        state.timeline_dragging() ? 0.0 : game.recordings().play_position(),
        0.0, duration > 0.0 ? duration : 0.0);

    const float fraction =
        duration > 0.0 ? static_cast<float>(shown / duration) : 0.0F;

    const replay_timeline_layout layout =
        layout_timeline(dialog_box,
                        {
                            .actions_top = actions_top,
                            .pause_width = state.hud().pause.at(
                                game.recordings().play_paused() ? 1 : 0),
                        },
                        duration, fraction);

    play_view::draw_replay_pause(game, frame, layout);
    state.draw_replay_meter(game, frame, layout);
    play_view::draw_replay_clock(game, frame, layout);
}

void play_view::draw_hud_top_buttons(core::game &game, frame &frame,
                                     bool replay) {
    play_view &state = *this;

    const std::string_view back =
        engine::i18n::tr(replay ? engine::i18n::key::commonBack
                                : engine::i18n::key::commonBackToMenu);

    const rect back_box{
        .x = hud_side,
        .y = hud_top,
        .w = state.hud().back,
        .h = hud_height,
    };

    if (frame.buttons().button(widget_key("play-back"), back_box, back,
                               hud_button_style())) {
        state.close_menus();
        game.return_menu_confirm_open() = true;
    }

    if (game.active_play_driver()->admin_available()) {
        const rect admin_box{
            .x = back_box.right() + hud_gap,
            .y = hud_top,
            .w = state.hud().admin,
            .h = hud_height,
        };

        const std::string_view admin =
            engine::i18n::tr(engine::i18n::key::adminPanel);

        if (frame.buttons().button(widget_key("play-admin"), admin_box, admin,
                                   hud_button_style())) {
            state.close_menus();
            state.admin_open() = true;
        }
    }
}

void play_view::draw_hud_action_buttons(core::game &game, frame &frame,
                                        const hud_action_rows &rows,
                                        const std::array<float, 7> &lefts,
                                        float first_row_y, bool observer,
                                        bool show_items) {
    play_view &state = *this;

    const std::array<hud_action, 7> actions =
        hud_action_specs(observer, show_items);

    const float pitch_y = hud_height + hud_action_gap;

    for (std::size_t index = 0; index < actions.size(); ++index) {
        const hud_action &action = actions.at(index);

        if (!action.visible) {
            continue;
        }

        const rect box{
            .x = lefts.at(index),
            .y = first_row_y +
                 (static_cast<float>(rows.row.at(index)) * pitch_y),
            .w = state.hud().actions.at(index),
            .h = hud_height,
        };

        button_style style = hud_button_style();

        if (action.kind == hud_action_kind::Search) {
            style.disabled = state.item_search_cooldown() > 0.0F;
        }

        if (frame.buttons().button(widget_key(action.id), box,
                                   engine::i18n::tr(action.key), style)) {
            state.close_menus();

            switch (action.kind) {
            case hud_action_kind::Server:
                state.server_open() = true;
                break;
            case hud_action_kind::Characters:
                state.characters_open() = true;
                break;
            case hud_action_kind::History:
                state.history_open() = true;
                break;
            case hud_action_kind::Search:
                if (play::room_driver *driver =
                        game.active_play_driver()->as_room_driver();
                    driver != nullptr) {
                    driver->submit_item_action(item::action_kind::Search, 0, 0);
                    state.item_search_cooldown() = item_search_cooldown_seconds;
                }

                break;
            case hud_action_kind::Backpack:
                state.items_backpack_open() = true;
                break;
            case hud_action_kind::Stand:
                state.stand_menu_open() = true;
                break;
            case hud_action_kind::Teleport:
                state.teleport_menu_open() = true;
                break;
            case hud_action_kind::Move:
                state.move_menu_open() = true;
                break;
            }
        }
    }
}

void play_view::draw_hud(core::game &game, frame &frame) {
    play_view &state = *this;
    const bool replay = game.recordings().playback() != nullptr;
    const bool observer = game.active_play_driver()->observer_mode();
    const bool show_items = !replay && !observer;
    const std::array<bool, 7> shown = hud_action_visibility(show_items);

    state.measure_hud(game, frame);
    state.draw_hud_top_buttons(game, frame, replay);

    const rect dialog_box = play_dialogue_box(frame);

    // The row hangs from the dialog's right edge and can only grow left to the
    // screen's own margin, so a button that would pass it takes a row above
    // instead of an unreachable place off screen.
    const hud_action_rows rows =
        stack_hud_actions(state, shown, dialog_box.right() - hud_side);

    const std::array<float, 7> lefts =
        hud_action_lefts(state, shown, rows, dialog_box.right());

    const float pitch_y = hud_height + hud_action_gap;

    const float rows_top = dialog_box.y - play_dialogue_top_gap - hud_height -
                           ((static_cast<float>(rows.count) - 1.0F) * pitch_y);

    // The stack grows upward from the row nearest the dialog and stops short
    // of the Back button rather than climbing over it.
    const float first_row_y =
        std::max(hud_top + hud_height + hud_gap, rows_top);

    state.hud().actions_top = first_row_y;

    state.draw_hud_action_buttons(game, frame, rows, lefts, first_row_y,
                                  observer, show_items);

    if (replay) {
        state.draw_replay_timeline(game, frame, dialog_box, first_row_y);
    }
}
} // namespace manotete::game::ui
