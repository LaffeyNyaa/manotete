#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/play/room.h"
#include "manotete/game/play/room_driver.h"
#include "manotete/game/play/rules.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/play_option_rows.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/screens.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using engine::ui::button_style;
constexpr float option_height = 48.0F;
constexpr float option_pitch = 56.0F;
constexpr float option_margin = 8.0F;
constexpr float option_padding = 28.0F;
constexpr float option_label_padding = 24.0F;
constexpr float options_minimum_share = 0.32F;
constexpr float options_maximum_share = 0.60F;
constexpr float options_maximum_height_share = 0.68F;

/// The menu rows sit over the dimmed stage, so their faces stay see-through at
/// a constant share; `style.alpha` keeps the whole panel's fade and multiplies
/// on top of this.
constexpr float option_face_alpha = 0.5F;
} // namespace

void play_view::activate_option(core::game &game, const menu_option_row &row) {
    play_view &state = *this;
    play::driver *driver = game.active_play_driver();

    if (driver == nullptr || !row.enabled) {
        return;
    }

    switch (row.kind) {
    case menu_option_kind::Move:
        driver->submit_move(static_cast<int>(row.value));
        break;
    case menu_option_kind::Stand:
        driver->submit_stand(row.value);
        break;
    case menu_option_kind::Expression:
        driver->submit_expression(row.value);
        break;
    case menu_option_kind::Tone:
        if (row.value < static_cast<std::uint32_t>(data::tts_tone::Count)) {
            state.tone() = static_cast<data::tts_tone>(row.value);
        }

        break;
    case menu_option_kind::Preset:
        if (play::room_driver *room = driver->as_room_driver()) {
            room->submit_preset(static_cast<std::size_t>(row.value));
        }

        break;
    case menu_option_kind::Teleport:
        driver->submit_teleport(row.value);
        break;
    default:
        break;
    }

    state.close_menus();
}

/// What activating a row does; the close row and the empty placeholders carry
/// `None`, so they only close the menu.
/// @param state Read-only state consulted for this frame.
menu_option_kind open_menu_kind(const play_view &state) {
    if (state.expression_menu_open()) {
        return menu_option_kind::Expression;
    }

    if (state.tone_menu_open()) {
        return menu_option_kind::Tone;
    }

    if (state.preset_menu_open()) {
        return menu_option_kind::Preset;
    }

    if (state.stand_menu_open()) {
        return menu_option_kind::Stand;
    }

    if (state.teleport_menu_open()) {
        return menu_option_kind::Teleport;
    }

    return state.move_menu_open() ? menu_option_kind::Move
                                  : menu_option_kind::None;
}

/// Captures the rows and the widest label once, so the option list keeps the
/// options the player opened it with and never measures them again.
/// @param game Game services supplying state, settings and engine handles.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param kind Category discriminator selecting the handled case.
/// @throws std::bad_alloc when allocating state or buffers.
void play_view::capture_rows(core::game &game, frame &frame,
                             menu_option_kind kind) {
    play_view &state = *this;
    const play::room &room = *game.active_play_room();

    state.menu_rows().clear();

    switch (kind) {
    case menu_option_kind::Move:
        detail::play_option_rows::build_move(room, state.menu_rows());
        break;
    case menu_option_kind::Stand:
        detail::play_option_rows::build_stand(room, state.menu_rows());
        break;
    case menu_option_kind::Expression:
        detail::play_option_rows::build_expression(room, state.menu_rows());
        break;
    case menu_option_kind::Tone:
        detail::play_option_rows::build_tone(state, state.menu_rows());
        break;
    case menu_option_kind::Preset:
        detail::play_option_rows::build_preset(room, state.menu_rows());
        break;
    case menu_option_kind::Teleport:
        detail::play_option_rows::build_teleport(room, state.menu_rows());
        break;
    case menu_option_kind::None:
        break;
    }

    state.menu_rows().push_back({
        .label = std::string(engine::i18n::tr(engine::i18n::key::menuClose)),
        .id = widget_key("play-option-close"),
    });

    float widest = 0.0F;

    for (menu_option_row &row : state.menu_rows()) {
        row.text_width = frame.surfaces().text().measure(
            row.label, measure_style(engine::ui::theme::body_size));

        widest = std::max(widest, row.text_width);
    }

    state.menu_rows_width() = widest;
}

void play_view::draw_option_rows(core::game &game, frame &frame,
                                 const rect &container,
                                 const option_row_layout &layout) {
    play_view &state = *this;
    const std::vector<menu_option_row> &rows = state.menu_rows();
    const widget_id scroll_id = widget_key("play-options-scroll");
    const float content_height = static_cast<float>(rows.size()) * option_pitch;

    const float offset =
        frame.scrolling().scroll_area(scroll_id, container, content_height);

    float y = container.y + option_margin - offset;

    for (const menu_option_row &row : rows) {
        const rect box{
            .x = container.x,
            .y = y,
            .w = layout.row_width,
            .h = option_height,
        };

        if (box.bottom() >= container.y && box.y <= container.bottom()) {
            button_style style;
            style.font_size = engine::ui::theme::body_size;
            style.disabled = !row.enabled;
            style.alpha = layout.opacity;
            style.face_alpha = option_face_alpha;

            const std::string_view shown =
                row.text_width <= layout.label_width
                    ? std::string_view(row.label)
                    : play_shared_helpers::elided(
                          frame, row.label, engine::ui::theme::body_size,
                          layout.label_width, state.elided_label());

            if (frame.buttons().button(row.id, box, shown, style)) {
                state.activate_option(game, row);
            }
        }

        y += option_pitch;
    }

    frame.scrolling().scroll_area_end(
        scroll_id, container,
        {.content_height = content_height, .offset = offset}, layout.opacity);
}

void play_view::draw_options(core::game &game, frame &frame) {
    play_view &state = *this;
    const menu_option_kind kind = open_menu_kind(state);

    // A menu is built once and held until its fade ends so a scene change
    // cannot swap the options under the player, but a HUD button closes the
    // old menu and opens its own in the same frame: the list belongs to the
    // kind the player asked for, and its offset to the kind that just left.
    const bool fresh =
        kind != menu_option_kind::None &&
        (state.menus().target == 0.0F || kind != state.menus_kind());

    if (kind != menu_option_kind::None) {
        state.menus_kind() = kind;
    }

    if (fresh) {
        state.capture_rows(game, frame, kind);
        frame.scrolling().scroll_reset(widget_key("play-options-scroll"));
    }

    state.menus().sync(kind != menu_option_kind::None);
    screen_helpers::advance_fade(frame, state.menus());

    const float opacity = state.menus().alpha();

    if (opacity <= 0.0F) {
        state.menus_kind() = menu_option_kind::None;
        state.menu_rows().clear();
        return;
    }

    const menu_option_kind shown_kind =
        kind != menu_option_kind::None ? kind : state.menus_kind();

    std::optional<input_block> guard;

    if (kind == menu_option_kind::None || opacity < 1.0F) {
        guard.emplace(frame);
    }

    frame.surfaces().draw().fill(frame.metrics().viewport(),
                                 play_overlay_dim.scaled_alpha(opacity));

    if (shown_kind == menu_option_kind::None) {
        return;
    }

    const auto screen_width = static_cast<float>(frame.metrics().dp_width());
    const auto screen_height = static_cast<float>(frame.metrics().dp_height());

    const float width = std::clamp(state.menu_rows_width() + option_padding,
                                   screen_width * options_minimum_share,
                                   screen_width * options_maximum_share);

    const float content_height =
        static_cast<float>(state.menu_rows().size()) * option_pitch;

    const rect container{
        .x = (screen_width - width) * 0.5F,
        .y = (screen_height -
              std::min(content_height,
                       screen_height * options_maximum_height_share)) *
             0.5F,
        .w = width,
        .h = std::min(content_height,
                      screen_height * options_maximum_height_share),
    };

    // The rows keep only the width the bar leaves when the panel really
    // scrolls, so its thumb never sits over the right end of a button that
    // fills the panel, and a short list spends every dp on its labels.
    const float row_width = engine::ui::widget_detail::scroll_content_width(
        container, content_height);

    state.draw_option_rows(
        game, frame, container,
        {
            .opacity = opacity,
            .row_width = row_width,
            .label_width = row_width - (engine::ui::theme::stroke * 2.0F) -
                           option_label_padding,
        });
}

void play_view::draw_play_options(core::game &game, frame &frame) {
    play_view &state = *this;
    state.draw_options(game, frame);
}
} // namespace manotete::game::ui
