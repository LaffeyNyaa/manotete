#include "manotete/game/ui/play_shared.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/play/layers.h"
#include "manotete/game/play/room.h"
#include "manotete/game/play/stage_motion.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
text_style measure_style(int size) {
    text_style style;
    style.size = size;
    return style;
}

std::string_view elided(frame_state &frame, std::string_view text, int size,
                        float width, std::string &out) {
    frame.text->elide(text, measure_style(size), width, out);
    return out;
}

void scroll_reset_when_hidden(frame_state &frame, const fade &value, bool open,
                              widget_id id) {
    if (!open && value.current <= 0.0F) {
        engine::ui::scroll_reset(frame, id);
    }
}

void draw_pane_face(frame_state &frame, const rect &pane, float opacity) {
    const engine::ui::corners radius =
        engine::ui::uniform_corners(engine::ui::theme::card_radius);

    frame.draw->fill_rounded(
        pane, engine::ui::theme::control.scaled_alpha(opacity), radius);

    frame.draw->stroke(pane, engine::ui::theme::border.scaled_alpha(opacity),
                       radius, engine::ui::theme::stroke);
}

bool draw_row_face(frame_state &frame, const widget_id &id, const rect &box,
                   bool enabled, bool selected, float opacity) {
    engine::ui::widget_state &widget = frame.state(id);

    const bool pressed = engine::ui::pressable(frame, id, box, widget, enabled);

    engine::ui::color face =
        selected
            ? engine::ui::theme::control_hover
            : engine::ui::mix(engine::ui::theme::control,
                              engine::ui::theme::control_hover, widget.hover);

    face =
        engine::ui::mix(face, engine::ui::theme::control_press, widget.press);

    const engine::ui::corners radius =
        engine::ui::uniform_corners(engine::ui::theme::control_radius);

    frame.draw->fill_rounded(box, face.scaled_alpha(opacity), radius);

    frame.draw->stroke(
        box,
        (selected
             ? engine::ui::theme::accent
             : engine::ui::mix(engine::ui::theme::border,
                               engine::ui::theme::border_hover, widget.hover))
            .scaled_alpha(opacity),
        radius, engine::ui::theme::stroke);

    return pressed;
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

bool play_chat_blocked(const play_state &state) {
    return play::any_play_layer_open(state);
}

bool play_layers_visible(const play_state &state) {
    return play::any_play_layer_visible(state);
}

bool play_menu_open(const play_state &state) {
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
    const std::int32_t scene = room.current_scene();

    return scene >= 0 && player.info.in_game != 0 &&
           !play_observer_role(player) && player.info.scene == scene;
}
} // namespace manotete::game::ui
