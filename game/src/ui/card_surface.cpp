#include "manotete/game/ui/card_surface.h"

#include <algorithm>
#include <cstdint>

#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/surfaces.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/widget_common.h"

namespace manotete::game::ui {
namespace {
using engine::gpu::texture_id;
using engine::ui::color;
using engine::ui::corners;
using engine::ui::frame_state;
using engine::ui::image_style;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::text_style;
using engine::ui::widget_id;
using engine::ui::widget_state;

namespace theme = engine::ui::theme;

constexpr float hover_speed = 8.0F;
constexpr float cross_margin = 6.0F;
constexpr float cross_size = 26.0F;
constexpr float bar_inset = 4.0F;
constexpr int cross_font = theme::small_size;
constexpr int plus_mark_size = 56;

const color plus_mark_color = theme::secondary;

/* The cross face keeps named aliases here rather than the bare theme tokens it
   resolves to: draw_card_cross hands the three steps to with_state
   positionally, and the plain danger_* names read as swappable arguments.
   Elsewhere the tokens are passed by field or mixed inline, so they need no
   renaming. */
const color cross_background = theme::danger_press;
const color cross_hover = theme::danger;
const color cross_active = theme::danger_deep;

color with_state(const color &base, const color &hover, const color &press,
                 float hover_amount, float press_amount) {
    const color value = engine::ui::mix(base, hover, hover_amount);
    return engine::ui::mix(value, press, press_amount);
}

/** The face's corner is always one stroke tighter than the box's, floored so a
    deeply zoomed card still rounds. */
corners face_corners(float radius) {
    return engine::ui::uniform_corners(std::max(1.0F, radius - theme::stroke));
}
} // namespace

card_geometry card_geometry_for(const rect &box, float radius) {
    return {
        .box = box,
        .face = box.inset(theme::stroke),
        .radius = radius,
    };
}

card_geometry card_geometry_flush(const rect &box, float radius) {
    return {
        .box = box,
        .face = box,
        .radius = radius,
    };
}

void draw_card_face(frame_state &frame, const card_geometry &card,
                    const card_face_look &look) {
    const corners outer = engine::ui::uniform_corners(card.radius);
    const corners inner = face_corners(card.radius);

    frame.draw->fill_rounded(card.box, look.tint.scaled_alpha(look.opacity),
                             outer);

    if (look.image != engine::gpu::texture_none) {
        image_style style;

        style.radius = inner;

        style.tint = color{
            .r = 255,
            .g = 255,
            .b = 255,
            .a = static_cast<std::uint8_t>(look.opacity * look.image_dim *
                                           255.0F),
        };

        if (look.fit == card_fit::Cover) {
            style.cover = true;
            frame.draw->image(look.image, card.face, style, look.image_aspect);
        } else {
            style.cover = false;

            const rect target =
                look.fit == card_fit::Contain
                    ? engine::ui::contain_rect(card.face.inset(theme::stroke),
                                               look.image_aspect)
                    : card.face;

            frame.draw->image(look.image, target, style, look.image_aspect);
        }
    }

    if (look.border.has_value()) {
        frame.draw->stroke(card.box, look.border->scaled_alpha(look.opacity),
                           outer, theme::stroke);
    }
}

void draw_card_feedback(frame_state &frame, const card_geometry &card,
                        const card_feedback &feedback) {
    const corners inner = face_corners(card.radius);

    if (feedback.hover > 0.0F) {
        frame.draw->fill_rounded(
            card.face,
            color{
                .r = 255,
                .g = 255,
                .b = 255,
                .a = static_cast<std::uint8_t>(feedback.hover * 0.16F * 255.0F *
                                               feedback.opacity),
            },
            inner);
    }

    if (feedback.press > 0.0F) {
        frame.draw->fill_rounded(
            card.face,
            color{
                .r = 0,
                .g = 0,
                .b = 0,
                .a = static_cast<std::uint8_t>(feedback.press * 0.24F * 255.0F *
                                               feedback.opacity),
            },
            inner);
    }

    // Cards have no outline; a selected one lifts in brightness instead.
    if (feedback.selected > 0.0F) {
        frame.draw->fill_rounded(
            card.face,
            color{
                .r = 255,
                .g = 255,
                .b = 255,
                .a = static_cast<std::uint8_t>(feedback.selected * 0.10F *
                                               255.0F * feedback.opacity),
            },
            inner);
    }
}

void draw_card_bar(frame_state &frame, const card_geometry &card,
                   const card_bar_look &bar) {
    if (bar.name.empty()) {
        return;
    }

    const corners inner = face_corners(card.radius);
    const float line_y = card.face.bottom() - bar.height - theme::stroke;

    const rect box{
        .x = card.face.x,
        .y = line_y + theme::stroke,
        .w = card.face.w,
        .h = bar.height,
    };

    const corners radius{
        .top_left = 0.0F,
        .top_right = 0.0F,
        .bottom_right = inner.bottom_right,
        .bottom_left = inner.bottom_left,
    };

    frame.draw->fill_rounded(box, theme::card_bar.scaled_alpha(bar.opacity),
                             radius);

    engine::ui::divider_h(frame, {.x = box.x, .y = line_y}, box.w,
                          theme::card_bar_line, bar.opacity);

    text_style style = engine::ui::make_text_style(
        bar.font, bar.tint.scaled_alpha(bar.opacity), text_align::Center,
        bar.height);

    style.ellipsis = bar.ellipsis;

    if (bar.clip) {
        frame.draw->push_clip(box);
    }

    frame.text->draw(*frame.draw, bar.name,
                     box.inset(bar_inset, 0.0F, bar_inset, 0.0F), style);

    if (bar.clip) {
        frame.draw->pop_clip();
    }
}

rect card_cross_slot(const card_geometry &card) {
    return {
        .x = card.face.right() - cross_margin - cross_size,
        .y = card.face.y + cross_margin,
        .w = cross_size,
        .h = cross_size,
    };
}

void draw_card_cross(frame_state &frame, widget_id id, widget_state &state,
                     const card_geometry &card, bool enabled, float opacity) {
    const rect box = card_cross_slot(card);

    const bool hot = enabled && frame.hot(box);

    frame.approach(state.hover, engine::ui::glide{
                                    .target = hot ? 1.0F : 0.0F,
                                    .speed = hover_speed,
                                });

    const bool held = frame.mouse_down && frame.pressed_id == id;

    frame.approach(state.press, engine::ui::glide{
                                    .target = held && enabled ? 1.0F : 0.0F,
                                    .speed = engine::ui::card_press_speed,
                                });

    const color face = with_state(cross_background, cross_hover, cross_active,
                                  state.hover, state.press);

    const corners radius = engine::ui::uniform_corners(theme::control_radius);

    frame.draw->fill_rounded(box, face.scaled_alpha(opacity), radius);

    frame.draw->stroke(box, cross_active.scaled_alpha(opacity), radius,
                       theme::stroke);

    engine::ui::widget_detail::label_centered(
        frame, box, "\xC3\x97", cross_font,
        theme::on_danger.scaled_alpha(opacity));
}

void draw_card_plus_mark(frame_state &frame, const card_geometry &card,
                         float opacity) {
    const text_style style = engine::ui::make_text_style(
        plus_mark_size, plus_mark_color.scaled_alpha(opacity),
        text_align::Center, card.box.h);

    frame.text->draw(*frame.draw, "+", card.box, style);
}
} // namespace manotete::game::ui
