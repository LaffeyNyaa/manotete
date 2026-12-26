#include "manotete/game/ui/play_shared.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/play/layers.h"
#include "manotete/game/play/room.h"
#include "manotete/game/play/stage_motion.h"
#include "manotete/game/ui/list_row.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
constexpr float overlay_body_gap = 12.0F;
constexpr float empty_line_height = 28.0F;
} // namespace

text_style measure_style(int size) {
    text_style style;
    style.size = size;
    return style;
}

std::string_view play_shared_helpers::elided(frame &frame,
                                             std::string_view text, int size,
                                             float width, std::string &out) {
    frame.surfaces().text().elide(text, measure_style(size), width, out);
    return out;
}

void play_shared_helpers::scroll_reset_when_hidden(frame &frame,
                                                   const fade &value, bool open,
                                                   widget_id id) {
    if (!open && !value.visible()) {
        frame.scrolling().scroll_reset(id);
    }
}

void play_shared_helpers::draw_pane_face(frame &frame, const rect &pane,
                                         float opacity) {
    const engine::ui::corners radius =
        engine::ui::uniform_corners(engine::ui::theme::card_radius);

    frame.surfaces().draw().fill_rounded(
        pane, engine::ui::theme::control.scaled_alpha(opacity), radius);

    frame.surfaces().draw().stroke(
        pane, engine::ui::theme::border.scaled_alpha(opacity), radius,
        engine::ui::theme::stroke);
}

bool play_shared_helpers::draw_row_face(frame &frame, const widget_id &id,
                                        const rect &box, bool enabled,
                                        bool selected, float opacity) {
    return list_row_helpers::list_row(
               frame, id, box, {.selected = selected, .enabled = enabled},
               opacity)
        .pressed;
}

float bots_appear_offset(float age) {
    if (age >= bots_appear_seconds) {
        return 0.0F;
    }

    const float decay = std::exp(-bots_spring_omega * age);

    return bots_appear_slide * (1.0F + (bots_spring_omega * age)) * decay;
}

float bots_appear_alpha(float age) {
    return std::min(1.0F, age / bots_appear_fade_seconds);
}

bool play_chat_blocked(const play_view &state) {
    return play::any_play_layer_open(state);
}

bool play_layers_visible(const play_view &state) {
    return play::any_play_layer_visible(state);
}

bool play_menu_open(const play_view &state) {
    return play::any_play_layer_open(state, play::play_layer_kind::Menu);
}

bool play_room_role(const play::player &player) {
    return player.info.virtual_role != 0;
}

bool play_observer_role(const play::player &player) {
    return player.info.observer != 0;
}

bool play_listed_player(const play::player &player) {
    return play::listed(player);
}

bool play_present_character(const play::room &room,
                            const play::player &player) {
    const std::optional<std::int32_t> scene = room.current_scene();

    return scene.has_value() && player.info.in_game != 0 &&
           !play_observer_role(player) && player.info.scene == scene;
}

/// Draws a panel's empty state; the history panel calls it from another
/// translation unit.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param body Inner body rectangle in logical pixels.
/// @param text Borrowed UTF-8 text; must outlive the call.
/// @param opacity Clamped fade opacity in 0 to 1.
/// @return Computed value in the units of the surrounding layout.
float play_shared_helpers::draw_empty(frame &frame, const rect &body,
                                      std::string_view text, float opacity) {
    screen_helpers::label(
        frame, {.x = body.x, .y = body.y, .w = body.w, .h = empty_line_height},
        text, static_cast<int>(engine::ui::theme::small_size),
        engine::ui::theme::secondary.scaled_alpha(opacity),
        engine::ui::text_align::Left);

    return body.y + empty_line_height;
}

std::string_view display_character_name(const play::player &player) {
    if (play_observer_role(player)) {
        return engine::i18n::tr(engine::i18n::key::roleObserver);
    }

    if (player.info.in_game == 0) {
        return engine::i18n::tr(engine::i18n::key::characterNone);
    }

    if (!player.character.name.empty()) {
        return player.character.name;
    }

    return net::wire_text(player.info.character_name);
}

std::string_view display_player_name(const play::player &player) {
    if (play_room_role(player)) {
        return engine::i18n::tr(engine::i18n::key::roleUnclaimed);
    }

    return net::wire_text(player.info.nickname);
}

rect overlay_body(const frame &frame) {
    const rect area = page_area(frame);

    return {
        .x = area.x,
        .y = area.y + header_height + overlay_body_gap,
        .w = area.w,
        .h = area.h - header_height - overlay_body_gap,
    };
}
} // namespace manotete::game::ui
