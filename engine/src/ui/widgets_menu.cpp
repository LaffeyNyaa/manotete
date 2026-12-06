#include "mano/engine/ui/widgets.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

#include "mano/engine/core/anim.h"
#include "mano/engine/ui/text_engine.h"
#include "mano/engine/ui/widget_common.h"

namespace mano::engine::ui {

using namespace widget_detail;

bool dropdown_button(frame_state &frame, widget_id id, const rect &box,
                     std::string_view label, bool &open, bool enabled,
                     float opacity) {
    widget_state &state = frame.state(id);
    const bool activated = pressable(frame, id, box, state, enabled);
    const float alpha = std::clamp(opacity, 0.0f, 1.0f);

    if (activated) {
        open = !open;
    }

    const corners radius{theme::control_radius};

    const float on = std::clamp(state.enabled, 0.0f, 1.0f);

    color face = with_state(theme::control, theme::control_hover,
                            theme::control_press, state.hover, state.press);

    color line = with_state(theme::border, theme::border_hover,
                            theme::border_press, state.hover, state.press);

    color text = mix(theme::body_text, theme::body_text_hover, state.hover);

    if (open) {
        face = theme::control_hover;
        line = theme::border_strong;
    }

    face = mix(theme::control_disabled, face, on);
    line = mix(theme::border_disabled, line, on);
    text = mix(theme::disabled_text, text, on);

    frame.draw->fill_rounded(box, face.scaled_alpha(alpha), radius);
    frame.draw->stroke(box, line.scaled_alpha(alpha), radius, theme::stroke);

    label_centered(frame, box.inset(theme::stroke, 0.0f, theme::stroke, 0.0f),
                   label, 18, text.scaled_alpha(alpha));

    text_style arrow = make_text_style(
        18, mix(theme::disabled_text, theme::secondary, on).scaled_alpha(alpha),
        text_align::Center);

    arrow.line_height = box.h;

    frame.text->draw(*frame.draw, "\xE2\x96\xBC",
                     {box.right() - 40.0f, box.y, 30.0f, box.h}, arrow);

    return activated;
}

namespace {

constexpr float dropdown_item_height = 38.0f;
constexpr float dropdown_radius = 8.0f;

/** The wheel and the pan scroll every scrollable panel to its target with the
    same glide, so the dropdown and a generic scroll area never feel different.
 */
constexpr float scroll_rate = 22.0f;

constexpr float scroll_snap = 0.05f;

rect dropdown_panel_rect(const frame_state &frame, const rect &value_box,
                         std::size_t option_count, float shown) {
    const float top = value_box.y + 40.0f + (1.0f - shown) * 6.0f;

    const float available =
        std::max(0.0f, frame.viewport.bottom() - top - 8.0f);

    const float height =

        std::min(

            {320.0f, available,
             static_cast<float>(option_count) * dropdown_item_height + 2.0f});

    return {value_box.x, top, value_box.w, height};
}

struct visible_rows {
    std::size_t begin = 0;
    std::size_t end = 0;
};

/** The half-open row range a panel of `height` shows at `offset`, so a long
    list only paints what the clip can show. */
visible_rows visible_row_range(std::size_t option_count, float offset,
                               float height) {
    visible_rows range;

    const auto first = static_cast<std::size_t>(offset / dropdown_item_height);

    range.begin = std::min(option_count, first);

    const auto end = static_cast<std::size_t>(
        std::ceil((offset + height) / dropdown_item_height));

    range.end = std::min(option_count, end);

    return range;
}

} // namespace

rect dropdown_panel_box(const frame_state &frame, const rect &value_box,
                        std::size_t option_count, float reveal) {
    return dropdown_panel_rect(frame, value_box, option_count,
                               std::clamp(reveal, 0.0f, 1.0f));
}

void dropdown_panel(frame_state &frame, widget_id id, const rect &value_box,
                    const std::vector<std::string> &options,
                    [[maybe_unused]] int selected, float reveal,
                    float opacity) {
    const float shown = std::clamp(reveal, 0.0f, 1.0f);
    const float tone = std::clamp(opacity, 0.0f, 1.0f);
    const float alpha = shown * tone;

    const rect panel =
        dropdown_panel_rect(frame, value_box, options.size(), shown);

    const rect inner = panel.inset(theme::stroke);

    const float content =
        static_cast<float>(options.size()) * dropdown_item_height;

    const float maximum = std::max(0.0f, content - inner.h);

    widget_state &state = frame.state(id);

    bool follow_pointer = false;

    if (panel.contains(frame.mouse) && frame.wheel != 0.0f &&
        !frame.wheel_used) {
        state.scroll -= frame.wheel * wheel_step;
        frame.wheel_used = true;
    }

    if (panel.contains(frame.mouse) && frame.touch.panning) {
        state.scroll -= frame.touch.pan_delta.y;
        follow_pointer = true;
    }

    const rect track{inner.right() - scrollbar_width + 3.0f, inner.y + 2.0f,
                     scrollbar_bar, inner.h - 4.0f};

    const float bar_height = std::max(
        scrollbar_minimum, track.h * (inner.h / std::max(content, 1.0f)));

    const float range = std::max(track.h - bar_height, 0.0f);

    if (maximum > 0.0f && frame.interactive && !frame.blocked &&
        frame.mouse_pressed && frame.pressed_id == 0 &&
        panel.contains(frame.mouse) && frame.mouse.x >= track.x - 3.0f) {
        frame.pressed_id = id;
        state.dragging = true;
    }

    if (state.dragging && frame.mouse_down && range > 0.0f) {
        const float local = frame.mouse.y - track.y - bar_height * 0.5f;
        state.scroll = std::clamp(local / range, 0.0f, 1.0f) * maximum;
        follow_pointer = true;
    }

    if (frame.mouse_released) {
        state.dragging = false;
    }

    if (maximum <= 0.0f) {
        state.scroll = 0.0f;
        state.scroll_shown = 0.0f;
    } else {
        state.scroll = std::clamp(state.scroll, 0.0f, maximum);

        state.scroll_shown = std::clamp(state.scroll_shown, 0.0f, maximum);

        if (follow_pointer ||
            std::fabs(state.scroll_shown - state.scroll) < scroll_snap) {
            state.scroll_shown = state.scroll;
        } else {
            state.scroll_shown = engine::core::ease(
                state.scroll_shown, state.scroll, frame.dt, scroll_rate);
        }
    }

    frame.popup_wheel_area = panel;

    const corners radius{dropdown_radius};

    const auto fade = [alpha](const color &value) {
        return value.scaled_alpha(alpha);
    };

    frame.draw->fill_rounded(panel, fade(theme::dialog), radius);

    frame.draw->stroke(panel, fade(theme::border_strong), radius,
                       theme::stroke);

    frame.draw->push_clip(inner);

    const visible_rows rows =
        visible_row_range(options.size(), state.scroll_shown, inner.h);

    for (std::size_t index = rows.begin; index < rows.end; ++index) {
        const rect row{inner.x,
                       inner.y - state.scroll_shown +
                           static_cast<float>(index) * dropdown_item_height,
                       inner.w, dropdown_item_height};

        const rect visible_row = row.intersect(inner);
        const bool hot = !frame.blocked && visible_row.contains(frame.mouse);

        const widget_id item_id = id * 31u + static_cast<widget_id>(index) + 1u;
        widget_state &item_state = frame.state(item_id);

        const bool held =
            hot && frame.mouse_down && frame.pressed_id == item_id;

        frame.approach(item_state.press, held ? 1.0f : 0.0f, card_press_speed);

        if (hot || item_state.press > 0.0f) {
            const float corner = dropdown_radius - theme::stroke;

            const corners highlight_radius{
                index == rows.begin ? corner : 0.0f,
                index == rows.begin ? corner : 0.0f,
                index + 1 == rows.end ? corner : 0.0f,
                index + 1 == rows.end ? corner : 0.0f};

            const color highlight = mix(theme::control_hover,
                                        theme::control_press, item_state.press);

            frame.draw->fill_rounded(visible_row, fade(highlight),
                                     highlight_radius);
        }

        label_centered(frame, row.inset(12.0f, 0.0f, 12.0f, 0.0f),
                       options[index], 18,
                       fade(hot ? theme::body_text_hover : theme::body_text));
    }

    // scroll_area_end pops the clip this panel pushed before drawing the bar.
    if (maximum > 0.0f) {
        scroll_area_end(frame, id, inner, content, state.scroll_shown, alpha);
    } else {
        frame.draw->pop_clip();
    }
}

int dropdown_panel_pick(frame_state &frame, widget_id id, const rect &value_box,
                        std::size_t option_count) {
    if (frame.blocked) {
        return -1;
    }

    const rect panel =
        dropdown_panel_rect(frame, value_box, option_count, 1.0f);

    const rect inner = panel.inset(theme::stroke);

    const float content =
        static_cast<float>(option_count) * dropdown_item_height;

    const float maximum = std::max(0.0f, content - inner.h);

    const float scroll =
        std::clamp(frame.state(id).scroll_shown, 0.0f, maximum);

    int picked = -1;

    for (std::size_t index = 0; index < option_count; ++index) {
        const rect item{inner.x,
                        inner.y - scroll +
                            static_cast<float>(index) * dropdown_item_height,
                        inner.w, dropdown_item_height};

        if (item.bottom() <= inner.y || item.y >= inner.bottom()) {
            continue;
        }

        const widget_id item_id = id * 31u + static_cast<widget_id>(index) + 1u;

        const bool hot = inner.contains(frame.mouse) &&
                         item.contains(frame.mouse) &&
                         (maximum <= 0.0f ||
                          frame.mouse.x < inner.right() - scrollbar_width);

        if (hot && frame.mouse_pressed && frame.pressed_id == 0) {
            frame.pressed_id = item_id;
        }

        if (frame.mouse_released && frame.pressed_id == item_id) {
            frame.pressed_id = 0;

            if (hot) {
                picked = static_cast<int>(index);
            }
        }
    }

    return picked;
}

void progress_bar(frame_state &frame, const rect &box, float fraction) {
    const corners radius{box.h * 0.5f};

    frame.draw->fill_rounded(box, theme::input, radius);
    frame.draw->stroke(box, theme::border, radius, theme::stroke);

    const float amount = std::clamp(fraction, 0.0f, 1.0f);

    if (amount > 0.0f) {
        frame.draw->fill_gradient(
            {box.x, box.y, std::max(radius.top_left, box.w * amount), box.h},

            theme::accent_gradient_top, theme::accent_gradient_bottom, radius);
    }

    char percent[16] = {};

    std::snprintf(percent, sizeof(percent), "%d%%",
                  static_cast<int>(std::lround(amount * 100.0f)));

    text_style style =
        make_text_style(14, theme::body_text, text_align::Center);

    style.line_height = box.h - theme::stroke * 2.0f;
    draw_text(frame, box.inset(theme::stroke), percent, style);
}

card_result card(frame_state &frame, widget_id id, const rect &box,
                 const card_style &style) {
    widget_state &state = frame.state(id);
    card_result result;
    const float opacity = std::clamp(style.opacity, 0.0f, 1.0f);
    const bool enabled = !style.disabled;
    const bool interactive = enabled && opacity >= 1.0f;

    const auto fade = [opacity](const color &value) {
        return value.scaled_alpha(opacity);
    };

    const rect delete_box = {box.right() - delete_margin - delete_size,
                             box.y + delete_margin, delete_size, delete_size};

    bool over_delete = false;

    if (style.deletable && interactive && frame.hot(delete_box) &&
        frame.mouse_pressed && frame.pressed_id == 0) {
        frame.pressed_id = id;
        state.dragging = true;
        over_delete = true;
    }

    // The press decides which action the release completes, so dragging from
    // the body onto the cross must not delete and the other way must not open.
    if (frame.pressed_id == id && frame.mouse_down && style.deletable &&
        state.dragging && interactive && frame.hot(delete_box)) {
        over_delete = true;
    }

    if (frame.mouse_released && frame.pressed_id == id) {
        frame.pressed_id = 0;

        const bool delete_armed = state.dragging;
        state.dragging = false;

        if (interactive) {
            if (delete_armed && frame.hot(delete_box)) {
                result.deleted = true;
            } else if (!delete_armed && frame.hot(box)) {
                result.pressed = true;
            }
        }
    }

    const bool hot = interactive && frame.hot(box);

    frame.approach(state.hover, hot && !over_delete ? 1.0f : 0.0f, hover_speed);

    const bool held = interactive && frame.mouse_down &&
                      frame.pressed_id == id && !over_delete;

    frame.approach(state.press, held ? 1.0f : 0.0f, card_press_speed);

    if (hot && frame.mouse_pressed && frame.pressed_id == 0) {
        frame.pressed_id = id;
        state.dragging = false;
    }

    const corners radius{theme::card_radius};
    color line = theme::border;

    if (style.selected) {
        line = theme::accent;
    } else if (state.press > 0.0f) {
        line = mix(line, theme::accent_deep, state.press);
    } else {
        line = mix(line, theme::border_hover, state.hover);
    }

    if (!enabled) {
        line = theme::border;
    }

    frame.draw->fill_gradient(box, fade(theme::card_top), fade(theme::surface),
                              radius);

    if (style.image != gpu::texture_none) {
        image_style picture;
        picture.radius = corners{theme::card_radius};

        picture.tint =
            (enabled ? color{255, 255, 255, 255} : color{255, 255, 255, 115})

                .scaled_alpha(opacity);

        frame.draw->image(style.image, box, picture, style.image_aspect);
    }

    if (state.hover > 0.0f) {
        frame.draw->fill_rounded(
            box.inset(theme::stroke),

            color{255, 255, 255,
                  static_cast<std::uint8_t>(state.hover * 0.16f * 255.0f *
                                            opacity)},

            corners{theme::card_radius - theme::stroke});
    }

    if (state.press > 0.0f) {
        frame.draw->fill_rounded(
            box.inset(theme::stroke),

            color{0, 0, 0,
                  static_cast<std::uint8_t>(state.press * 0.24f * 255.0f *
                                            opacity)},

            corners{theme::card_radius - theme::stroke});
    }

    if (!style.name.empty()) {
        const float bar_height = 28.0f;

        const rect bar{box.x + theme::stroke,
                       box.bottom() - theme::stroke - bar_height,
                       box.w - theme::stroke * 2.0f, bar_height};

        const corners bar_radius{0.0f, 0.0f, theme::card_radius - theme::stroke,
                                 theme::card_radius - theme::stroke};

        frame.draw->fill_rounded(bar, fade(theme::card_bar), bar_radius);
        frame.draw->fill({bar.x, bar.y, bar.w, theme::stroke},
                         fade(theme::card_bar_line));

        text_style name_style = make_text_style(
            theme::card_name_size, fade(theme::body_text), text_align::Center);

        name_style.line_height = bar_height;

        frame.text->draw(*frame.draw, style.name,
                         bar.inset(4.0f, 0.0f, 4.0f, 0.0f), name_style);
    }

    if (style.plus) {
        text_style plus_style =
            make_text_style(56, fade(rgb(0xB23A46)), text_align::Center);

        plus_style.line_height = box.h;
        frame.text->draw(*frame.draw, "+", box, plus_style);
    }

    frame.draw->stroke(box, fade(line), radius, theme::stroke);

    if (style.deletable && enabled) {
        const corners delete_radius{theme::control_radius};
        color face = theme::accent_press;
        color cross = theme::body_text;

        if (over_delete) {
            face = theme::accent;
            cross = theme::on_accent;
        }

        frame.draw->fill_rounded(delete_box, fade(face), delete_radius);

        frame.draw->stroke(delete_box, fade(theme::accent_deep), delete_radius,
                           theme::stroke);

        label_centered(frame, delete_box, "\xC3\x97", 16, fade(cross));
    }

    return result;
}

void modal_backdrop(frame_state &frame, float opacity) {
    frame.draw->fill(frame.viewport,
                     theme::dim.scaled_alpha(std::clamp(opacity, 0.0f, 1.0f)));
}

float scroll_area(frame_state &frame, widget_id id, const rect &box,
                  float content_height) {
    widget_state &state = frame.state(id);
    const float view_height = box.h;
    const float maximum = std::max(0.0f, content_height - view_height);

    if (maximum <= 0.0f) {
        state.scroll = 0.0f;
        state.scroll_shown = 0.0f;
    } else {
        bool follow_pointer = false;

        if (frame.interactive && !frame.blocked && frame.hot(box) &&
            frame.wheel != 0.0f && !frame.wheel_used &&
            !frame.popup_wheel_area.contains(frame.mouse) &&
            !frame.text_scroll_area.contains(frame.mouse)) {
            state.scroll -= frame.wheel * wheel_step;
            frame.wheel_used = true;
        }

        if (frame.interactive && !frame.blocked && frame.hot(box) &&
            frame.touch.panning &&
            !frame.popup_wheel_area.contains(frame.mouse) &&
            !frame.text_scroll_area.contains(frame.mouse)) {
            state.scroll -= frame.touch.pan_delta.y;
            follow_pointer = true;
        }

        const rect track{box.right() - scrollbar_width + 3.0f, box.y + 2.0f,
                         scrollbar_bar, box.h - 4.0f};

        const float bar_height =
            std::max(scrollbar_minimum,
                     track.h * (view_height / std::max(content_height, 1.0f)));

        const float range = std::max(track.h - bar_height, 0.0f);

        if (frame.interactive && !frame.blocked && frame.mouse_pressed &&
            frame.pressed_id == 0 && frame.hot(box) &&
            frame.mouse.x >= track.x - 3.0f) {
            frame.pressed_id = id;
            state.dragging = true;
        }

        if (state.dragging && frame.mouse_down && range > 0.0f) {
            const float local = frame.mouse.y - track.y - bar_height * 0.5f;
            state.scroll = std::clamp(local / range, 0.0f, 1.0f) * maximum;
            follow_pointer = true;
        }

        if (frame.mouse_released || frame.touch.long_pressed) {
            state.dragging = false;
        }

        state.scroll = std::clamp(state.scroll, 0.0f, maximum);
        state.scroll_shown = std::clamp(state.scroll_shown, 0.0f, maximum);

        if (follow_pointer ||
            std::fabs(state.scroll_shown - state.scroll) < scroll_snap) {
            state.scroll_shown = state.scroll;
        } else {
            state.scroll_shown = engine::core::ease(
                state.scroll_shown, state.scroll, frame.dt, scroll_rate);
        }
    }

    frame.draw->push_clip(box);

    return state.scroll_shown;
}

void scroll_area_end(frame_state &frame, widget_id id, const rect &box,
                     float content_height, float offset, float opacity) {
    frame.draw->pop_clip();

    const float alpha = std::clamp(opacity, 0.0f, 1.0f);

    const float view_height = box.h;
    const float maximum = std::max(0.0f, content_height - view_height);

    if (maximum <= 0.0f) {
        return;
    }

    widget_state &state = frame.state(id);

    const rect track{box.right() - scrollbar_width + 3.0f, box.y + 2.0f,
                     scrollbar_bar, box.h - 4.0f};

    const float bar_height =
        std::max(scrollbar_minimum,
                 track.h * (view_height / std::max(content_height, 1.0f)));

    const float range = std::max(track.h - bar_height, 0.0f);
    const float position = maximum > 0.0f ? offset / maximum : 0.0f;

    const rect bar{track.x, track.y + position * range, scrollbar_bar,
                   std::min(bar_height, track.h)};

    const bool hot = frame.interactive && !frame.blocked &&
                     box.contains(frame.mouse) &&
                     frame.mouse.x >= track.x - 3.0f;

    const color bar_color = state.dragging
                                ? theme::accent_press
                                : (hot ? theme::accent : theme::scroll_bar);

    frame.draw->fill_rounded(track, theme::scroll_track.scaled_alpha(alpha),
                             corners{scrollbar_bar * 0.5f});

    frame.draw->fill_rounded(bar, bar_color.scaled_alpha(alpha),
                             corners{scrollbar_bar * 0.5f});
}

} // namespace mano::engine::ui
